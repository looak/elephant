#include <gtest/gtest.h>
#include <array>

#include <io/fen_parser.hpp>
#include <core/chessboard.hpp>
#include <io/printer.hpp>
#include <position/hash_zobrist.hpp>

#include "chess_positions.hpp"


namespace ElephantTest {
////////////////////////////////////////////////////////////////

/**
 * @file fen_parser_test.cpp
 * @brief Testing serializing and deserializing functionality of fen parser.
 * @author Alexander Loodin Ek    */
class FenParserFixture : public ::testing::Test {
public:
    virtual void SetUp(){

    };
    virtual void TearDown(){};

};
////////////////////////////////////////////////////////////////
TEST_F(FenParserFixture, Initialize)
{
    Chessboard board;
    std::string empty = "";
    bool result = io::fen_parser::deserialize(empty.c_str(), board);
    EXPECT_FALSE(result);
}

TEST_F(FenParserFixture, MissingOrExtraKing_Rejected)
{
    Chessboard board;
    EXPECT_FALSE(io::fen_parser::deserialize("8/8/8/8/8/8/8/4K3 w - - 0 1", board));        // no black king
    EXPECT_FALSE(io::fen_parser::deserialize("4k3/8/8/8/8/8/8/8 b - - 0 1", board));        // no white king
    EXPECT_FALSE(io::fen_parser::deserialize("4k3/8/8/8/8/8/8/3KK3 w - - 0 1", board));     // two white kings
    EXPECT_TRUE(io::fen_parser::deserialize("4k3/8/8/8/8/8/8/4K3 w - - 0 1", board));
}

TEST_F(FenParserFixture, StartingPosition)
{
    std::string startingPositionFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    Chessboard newGameBoard;
    PositionReader posReader = newGameBoard.readPosition();
    bool result = io::fen_parser::deserialize(startingPositionFen, newGameBoard);
    EXPECT_TRUE(result);

    EXPECT_EQ(0, newGameBoard.readHalfmoveClock());
    EXPECT_EQ(1, newGameBoard.readMoveCount());
    EXPECT_EQ(Set::WHITE, newGameBoard.readToPlay());
    EXPECT_FALSE(posReader.enPassant());
    EXPECT_TRUE(posReader.castling().hasAll());

    io::printer::position(std::cout, newGameBoard.readPosition());

    Chessboard expected;
    chess_positions::defaultStartingPosition(expected.editPosition());
    EXPECT_TRUE(expected.compare(newGameBoard));
}

TEST_F(FenParserFixture, StartingPosition_OnlyPositionNoState)
{
    // setup
    std::string startingPositionFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";    
    Position position;

    // do
    bool result = io::fen_parser::deserialize(startingPositionFen, position);

    // verify
    EXPECT_TRUE(result);

    Chessboard expected;
    chess_positions::defaultStartingPosition(expected.editPosition());
    position.edit().castling().grantAll();
    position.edit().enPassant().clear();

    EXPECT_TRUE(expected.compare(position));

    // without state
    std::string noStateFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR";
    Position positionNoState;
    result = io::fen_parser::deserialize(noStateFen, positionNoState);

    EXPECT_TRUE(result);
    position.edit().castling().clear();

    EXPECT_EQ(position, positionNoState);
}

// The so far longest game in the history of world championship chess.
// 2021 World Championship between Magnus Carlsen and Ian Nepomniachtchi.
// At this position, in game 6 Nepomniachtchi resigned.
TEST_F(FenParserFixture, NepomniachtchiResignsGameSix)
{
    std::string gameSixFen("3k4/5RN1/4P3/5P2/7K/8/8/6q1 b - - 2 136");
    Chessboard resultBoard;
    bool result = io::fen_parser::deserialize(gameSixFen, resultBoard);
    EXPECT_TRUE(result);
    // PrintBoard(testContext.board());
    EXPECT_EQ(2, resultBoard.readHalfmoveClock());
    EXPECT_EQ(136, resultBoard.readMoveCount());
    EXPECT_EQ(Set::BLACK, resultBoard.readToPlay());
    EXPECT_FALSE(resultBoard.readPosition().enPassant());
    EXPECT_TRUE(resultBoard.readPosition().castling().hasNone());

    Chessboard expected;
    chess_positions::nepomniachtchiResignsGameSix(expected.editPosition());
    expected.editState().moveCount = 136;
    expected.editState().halfmoveClock = 2;
    expected.editState().whiteToMove = false;
    // black to move, the hash carries the black to move key like the one loaded from the FEN.
    expected.editPosition().hash() = zobrist::updateBlackToMoveHash(expected.readPosition().hash());

    auto&& expitr = expected.readPosition().begin();
    auto&& resitr = resultBoard.readPosition().begin();
    while (expitr != expected.readPosition().end()) {
        auto expectedPiece = expitr.get();
        auto actualPiece = resitr.get();
        EXPECT_EQ(expectedPiece, actualPiece);
        ++expitr;
        ++resitr;
    }

    // adding this for sanity sake, making sure all our compares are actually agreeing on the result.
    EXPECT_TRUE(expected.compare(resultBoard)) << "This should essentially do the same thing as the while loop above.";

    // round trip
    std::string output;
    io::fen_parser::serialize(resultBoard, output);
    EXPECT_TRUE(result);
    EXPECT_EQ(gameSixFen, output);
}

TEST_F(FenParserFixture, PerftPositionThree)
{
    Chessboard testBoard;
    std::string fen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
    bool result = io::fen_parser::deserialize(fen, testBoard);

    EXPECT_TRUE(result);
    
    EXPECT_EQ(0, testBoard.readHalfmoveClock());
    EXPECT_EQ(1, testBoard.readMoveCount());
    EXPECT_EQ(Set::WHITE, testBoard.readToPlay());
    EXPECT_FALSE(testBoard.readPosition().enPassant());
    EXPECT_TRUE(testBoard.readPosition().castling().hasNone());
}

TEST_F(FenParserFixture, SerializeDefaultPosition)
{
    Chessboard testingBoard;
    chess_positions::defaultStartingPosition(testingBoard.editPosition());
    std::string output;
    bool result = io::fen_parser::serialize(testingBoard, output);

    const std::string expected = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    EXPECT_TRUE(result);
    EXPECT_EQ(expected, output);
}

TEST_F(FenParserFixture, EnPassantPlyMovePlay_RoundTripSerialize)
{
    Chessboard testingBoard;
    std::string fen("8/8/1k6/2b5/2pP4/8/5K2/8 b - d3 5 19");
    io::fen_parser::deserialize(fen, testingBoard);

    EXPECT_EQ(5, testingBoard.readHalfmoveClock());
    EXPECT_EQ(19, testingBoard.readMoveCount());
    EXPECT_EQ(Set::BLACK, testingBoard.readToPlay());
    auto sqr = testingBoard.readPosition().enPassant().readSquare();
    EXPECT_EQ(Square::D3, sqr);

    std::string output;
    bool result = io::fen_parser::serialize(testingBoard, output);
    EXPECT_EQ(fen, output);
    EXPECT_TRUE(result);
}

TEST_F(FenParserFixture, MoveCountPast255_IsClamped)
{
    // a long endgame from a tuning dataset, its fullmove number doesn't fit the byte it's kept in.
    Chessboard testingBoard;
    EXPECT_TRUE(io::fen_parser::deserialize("5k2/5P2/4B3/pK6/P7/2b5/8/8 b - - 32 261", testingBoard));
    EXPECT_EQ(32, testingBoard.readHalfmoveClock());
    EXPECT_EQ(255, testingBoard.readMoveCount());

    const std::string fen("5k2/5P2/4B3/pK6/P7/2b5/8/8 b - - 32 261");
    EXPECT_TRUE(io::fen_parser::deserialize(fen, testingBoard));
    EXPECT_EQ(255, testingBoard.readMoveCount());
}

TEST_F(FenParserFixture, Read_GivesTheSameBoardAsDeserialize)
{
    const std::string fen("r3k2r/2pb1ppp/2pp1q2/p7/1nP1B3/1P2P3/P2N1PPP/R2QK2R w KQkq a6 0 14");
    Chessboard expected;
    ASSERT_TRUE(io::fen_parser::deserialize(fen, expected));

    const std::optional<Chessboard> board = io::fen_parser::read(fen);
    ASSERT_TRUE(board.has_value());
    EXPECT_TRUE(board->compare(expected));
}

TEST_F(FenParserFixture, Read_GivesNothingForAFenThatDoesNotRead)
{
    EXPECT_FALSE(io::fen_parser::read("").has_value());
    EXPECT_FALSE(io::fen_parser::read("8/8/8/8/8/8/8/K6k w").has_value());
    EXPECT_FALSE(io::fen_parser::read("8/8/8/K6k w - - 0 1").has_value());
#if defined(EXCEPTIONS_ENABLED)
    // deserialize throws on this one, read doesn't.
    EXPECT_FALSE(io::fen_parser::read("8/8/8/8/8/8/8/K6k w - z9 0 1").has_value());
#endif
}

TEST_F(FenParserFixture, EmptyOrOnlySpaces_Rejected)
{
    Chessboard board;
    EXPECT_FALSE(io::fen_parser::deserialize("", board));
    EXPECT_FALSE(io::fen_parser::deserialize("", board.editPosition()));
    EXPECT_FALSE(io::fen_parser::deserialize(" ", board));
    // four and six spaces split into as many empty fields as a FEN has, so the count alone lets them through.
    EXPECT_FALSE(io::fen_parser::deserialize("    ", board));
    EXPECT_FALSE(io::fen_parser::deserialize("      ", board));
    EXPECT_FALSE(io::fen_parser::deserialize("    ", board.editPosition()));
    EXPECT_FALSE(io::fen_parser::read("").has_value());
    EXPECT_FALSE(io::fen_parser::read("     ").has_value());
}

TEST_F(FenParserFixture, NonAsciiByteInBoard_Rejected)
{
    Chessboard board;
    // an e with an acute accent, two bytes in UTF-8 and both negative as a char, where the white e pawn goes.
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPP\xC3\xA9PPP/RNBQKBNR w KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPP\xFFPPP/RNBQKBNR w KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR \xFF KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w \xFF - 0 1", board));
}

TEST_F(FenParserFixture, MissingTrailingFields_Rejected)
{
    Chessboard board;
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq", board));
    // a halfmove clock without the move number.
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0", board));
    // the move counters are optional as a pair.
    EXPECT_TRUE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", board));
}

TEST_F(FenParserFixture, EmptyField_Rejected)
{
    Chessboard board;
    // two spaces in a row leave an empty side to move, then an empty castling field.
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR  KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w  - 0 1", board));
}

TEST_F(FenParserFixture, RanksPastTheBoard_Rejected)
{
    Chessboard board;
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNRR w KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR9 w KQkq - 0 1", board));
    EXPECT_FALSE(io::fen_parser::deserialize("9/9/9/9/9/9/9/k7K w - - 0 1", board));
}

TEST_F(FenParserFixture, EnPassantAtTheEndOfAView_ReadsNoFurther)
{
    // the view ends at the en passant square, the 7 after it would make e37 of the rank if the parser read on.
    const std::string buffer("rnbqkbnr/pppp1ppp/8/8/3Pp3/8/PPP1PPPP/RNBQKBNR b KQkq d37");
    const std::string_view fen(buffer.data(), buffer.size() - 1);
    Chessboard board;
    ASSERT_TRUE(io::fen_parser::deserialize(fen, board));
    EXPECT_EQ(Square::D3, board.readPosition().enPassant().readSquare());
}

////////////////////////////////////////////////////////////////

}  // namespace ElephantTest