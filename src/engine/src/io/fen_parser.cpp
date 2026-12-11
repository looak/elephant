#include <io/fen_parser.hpp>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <exception>
#include <sstream>
#include <string>
#include <vector>

#include <elephant_gambit.hpp>
#include <core/chessboard.hpp>
#include <diagnostics/exceptions.hpp>
#include <math/cast.hpp>
#include <position/castling_state_info.hpp>
#include <position/hash_zobrist.hpp>
#include <system/platform.hpp>

namespace io {
namespace fen_parser {
namespace internals {
std::vector<std::string_view> tokenize(std::string_view s, char delim) {
    std::vector<std::string_view> tokens;

    while (true) {
        auto pos = s.find(delim);
        if (pos == std::string_view::npos) {
            if (!s.empty())
                tokens.push_back(s);
            break;
        }
        tokens.push_back(s.substr(0, pos));
        s.remove_prefix(pos + 1);
    }

    return tokens;
}
} // namespace internals

bool
deserializeCastling(std::string_view castlingStr, PositionEditor position)
{
    // two spaces in a row leave an empty field.
    if (castlingStr.empty())
        return false;

    byte castlingState = 0x00;
    if (castlingStr[0] != '-') {
        for (char cstling : castlingStr) {
            switch (cstling) {
                case 'k':
                    castlingState |= 0x04;
                    break;
                case 'q':
                    castlingState |= 0x08;
                    break;
                case 'K':
                    castlingState |= 0x01;
                    break;
                case 'Q':
                    castlingState |= 0x02;
                    break;
                default:
                    return false;
            }
        }
    }

    position.castling().write(castlingState);
    return true;
}

bool deserializeBoard(std::string_view fen, PositionEditor position)
{
    std::vector<std::string_view> ranks = internals::tokenize(fen, '/');
    if (ranks.empty())
        return false;

    // Handle case where the last rank may contain extra info (to move, castling, etc.)
    std::vector<std::string_view> lastRank = internals::tokenize(ranks.back(), ' ');
    if (lastRank.size() > 1) {
        ranks.pop_back();
        ranks.push_back(lastRank.front());
    }

    if (ranks.size() != 8)
        return false;

    auto boardWriter = position.begin();
    while (!ranks.empty()) {
        auto fileReader = ranks.back().begin();        
        while (fileReader != ranks.back().end()) {

            // <cctype> is undefined for a negative char, which is what a byte past ASCII is where char is signed.
            // No such byte is a piece or a count, and ChessPiece::fromString hands its char to <cctype> as it is.
            const auto symbol = static_cast<unsigned char>(*fileReader);
            if (symbol > 127)
                return false;

            if (std::isdigit(symbol)) {
                byte steps = 0;
                std::from_chars(&(*fileReader), &(*fileReader) + 1, steps);
                THROW_EXPR(steps > 0, ephant::io_error, "Steps can't be less than zero and should never be in this situation.");
                // ranks aren't checked for their length, only that the eight of them stay on the board.
                if (boardWriter.index() + steps > 64)
                    return false;
                boardWriter += steps;
            }
            else if (*fileReader == '/') {
                ++boardWriter;

            }
            else {
                ChessPiece piece;
                if (boardWriter.end() || !piece.fromString(*fileReader))
                    return false;

                position.placePiece(piece, boardWriter.square());
                ++boardWriter;
            }

            ++fileReader;
        }

        ranks.pop_back();
    }

    // search & evaluation take both kings as given, a board without exactly one king a side isn't a position.
    const auto& material = position.material();
    if (material.whiteKing().count() != 1 || material.blackKing().count() != 1)
        return false;

    return true;
}

bool
deserializeToPlay(std::string_view toPlayStr, Chessboard& outputBoard)
{
    if (toPlayStr.empty())
        return false;

    char value = (char)std::tolower(static_cast<unsigned char>(toPlayStr[0]));
    bool whiteToMove;
    if (value == 'w')
        whiteToMove = true;
    else if (value == 'b')
        whiteToMove = false;
    else
        return false;

    // the hash carries the black to move key whenever black is to move, toggle it when the side to move changes so the
    // hash matches zobrist::computeBoardHash and the same position reached by moves.
    if (outputBoard.readState().whiteToMove != whiteToMove) {
        auto& hash = outputBoard.editPosition().hash();
        hash = zobrist::updateBlackToMoveHash(hash);
    }
    outputBoard.editState().whiteToMove = whiteToMove;

    return true;
}

// a move counter, kept in a byte: clamped to 0-255, a long game's fullmove number goes past 255 and only counts.
byte
parseCounter(std::string_view token) {
    int value = 0;
    std::from_chars(token.data(), token.data() + token.size(), value);
    return static_cast<byte>(std::clamp(value, 0, 255));
}

bool
deserializeEnPassant(std::string_view enPassantStr, PositionEditor position, Set toPlay) {
    position.enPassant().clear();
    if (enPassantStr.size() > 1) {
        const bool isSquare = enPassantStr.size() == 2 && enPassantStr[0] >= 'a' && enPassantStr[0] <= 'h'
            && enPassantStr[1] >= '1' && enPassantStr[1] <= '8';
        THROW_EXPR(isSquare, ephant::io_error, "fen_parser :: Invalid en passant square.");
        // a build without exceptions doesn't throw above, and what follows makes a square out of anything.
        if (!isSquare)
            return false;
        byte file = checked_cast<byte>(enPassantStr[0] - 'a');
        // not atoi, the view isn't null terminated and atoi reads on past its end.
        byte rank = checked_cast<byte>(enPassantStr[1] - '1');
        const Square epSqr = to_square(file, rank);
        // the pawn that double pushed stands one rank further from its own side than the en passant square.
        const Square pushedPawn = rank < 4 ? shift_north(epSqr) : shift_south(epSqr);
        // drop an en passant square no pawn of the side to move could capture on, it doesn't change the position and
        // keeping it would make the hash differ from the same position reached by moves. Pins are ignored, see
        // en_passant::capture_possible.
        const u64 capturers = position.material().read(toPlay, pawnId).read();
        if (en_passant::capture_possible(capturers, pushedPawn))
            position.enPassant().writeSquare(epSqr);
    }
    return true;
}

bool deserialize(std::string_view input, PositionEditor outPosition)
{
    return deserializeBoard(input, outPosition);
}

bool deserialize(std::string_view input, Chessboard& outputBoard)
{
    std::vector<std::string_view> tokens = internals::tokenize(input, ' ');

    chess::ClearBoard(outputBoard);

    // board, side to move, castling & en passant, then either both move counters or neither.
    if (tokens.size() != 4 && tokens.size() != 6)
        return false;

    if (!deserializeBoard(tokens[0], outputBoard.editPosition()))
        return false;

    if (!deserializeToPlay(tokens[1], outputBoard))
        return false;

    if (!deserializeCastling(tokens[2], outputBoard.editPosition()))
        return false;

    if (!deserializeEnPassant(tokens[3], outputBoard.editPosition(), outputBoard.readToPlay()))
        return false;

    if (tokens.size() == 6) {
        outputBoard.editState().halfmoveClock = parseCounter(tokens[4]);
        outputBoard.editState().moveCount = parseCounter(tokens[5]);
    }

    return true;
}

std::optional<Chessboard> read(std::string_view fen)
{
    Chessboard board;
    try {
        if (!deserialize(fen, board))
            return std::nullopt;
    }
    catch (const std::exception&) {
        return std::nullopt;
    }
    return board;
}

bool serialize(const Chessboard& board, std::string& resultFen)
{
    auto position = board.readPosition();
    auto itr = position.begin();

    std::vector<std::string> ranks;
    byte rank = itr.rank();
    std::string strngBuilder;
    int emptyFiles = 0;
    while (itr != position.end()) {
        ChessPiece cp = itr.get();
        if (cp.isValid()) {
            if (emptyFiles > 0) {
                strngBuilder += std::to_string(emptyFiles);
                emptyFiles = 0;
            }

            strngBuilder += cp.toString();
        }
        else {
            emptyFiles++;
        }

        itr++;

        if (rank != itr.rank()) {
            if (emptyFiles > 0) {
                strngBuilder += std::to_string(emptyFiles);
                emptyFiles = 0;
            }

            rank = itr.rank();
            ranks.push_back(strngBuilder);
            strngBuilder.clear();
        }
    }

    auto rankItr = ranks.rbegin();
    strngBuilder.clear();
    while (true) {
        strngBuilder += (*rankItr);
        rankItr++;

        if (rankItr != ranks.rend())
            strngBuilder += '/';
        else
            break;
    }

    resultFen = strngBuilder;

    // set to move
    if (board.readState().whiteToMove)
        resultFen += " w";
    else
        resultFen += " b";

    resultFen += ' ';

    auto castlingState = position.castling();
    byte rawCastlingState = castlingState.read();
    if (rawCastlingState > 0) {
        if (rawCastlingState & 1)
            resultFen += "K";
        if (rawCastlingState & 2)
            resultFen += "Q";
        if (rawCastlingState & 4)
            resultFen += "k";
        if (rawCastlingState & 8)
            resultFen += "q";
    }
    else {
        resultFen += '-';
    }

    resultFen += ' ';

    if (position.enPassant())
        resultFen += position.enPassant().toString();
    else
        resultFen += '-';


    
    resultFen += ' ';

    resultFen += std::to_string(board.readState().halfmoveClock) + " ";
    resultFen += std::to_string(board.readState().moveCount);

    return true;
}

} // namespace fen_parser
} // namespace io