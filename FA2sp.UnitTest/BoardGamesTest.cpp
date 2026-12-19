#include <gtest/gtest.h>
#include "ExtraWindow/CNewEasterEgg/BoardSearch.h"
#include "ExtraWindow/CNewEasterEgg/BoardStyle.h"
#include "ExtraWindow/CNewEasterEgg/Chess.h"
#include "ExtraWindow/CNewEasterEgg/Gomoku.h"
#include "ExtraWindow/CNewEasterEgg/Xiangqi.h"

namespace
{
    template<class Board>
    int perft(const Board& board, int depth)
    {
        std::vector<typename Board::Move> moves;
        board.generate(moves);
        if (depth == 1) return int(moves.size());
        int total = 0;
        for (auto m : moves)
        {
            Board next = board;
            next.doMove(m);
            total += perft(next, depth - 1);
        }
        return total;
    }

    Chess::Board emptyChess()
    {
        Chess::Board b;
        b.squares.fill(0);
        b.rights = 0;
        b.squares[60] = Chess::King;
        b.squares[4] = -Chess::King;
        return b;
    }

    bool allows(const Chess::Board& b, Chess::Move m)
    {
        std::vector<Chess::Move> moves;
        b.generate(moves);
        return std::find(moves.begin(), moves.end(), m) != moves.end();
    }
}

TEST(GomokuTest, WinsBeforeBlockingAndRestoresAThreatAfterUndo)
{
    Gomoku::Board b;
    for (int i : {0, 1, 3, 4})
    {
        b.set(0, i, 1);
        b.set(7, i, 2);
    }
    EXPECT_EQ(b.bestMove(), std::make_pair(0, 2));
    b.set(0, 2, 1);
    EXPECT_TRUE(b.won(0, 2));
    b.set(0, 2, 0);
    b.set(0, 4, 0);
    EXPECT_EQ(b.bestMove(), std::make_pair(7, 2));
}

TEST(GomokuTest, CreatesAndDefendsForks)
{
    for (int side : {1, 2})
    {
        Gomoku::Board b;
        for (int n : {5, 6})
        {
            b.set(n, 7, side);
            b.set(7, n, side);
        }
        EXPECT_EQ(b.bestMove(), std::make_pair(7, 7));
        b.set(5, 7, 0);
        b.set(5, 7, side);
        EXPECT_EQ(b.bestMove(), std::make_pair(7, 7));
    }
}

TEST(XiangqiTest, OpeningMoveCountsAndIncrementalKeys)
{
    Xiangqi::Board b;
    b.reset();
    EXPECT_EQ(perft(b, 1), 44);
    EXPECT_EQ(perft(b, 2), 1920);
    EXPECT_EQ(perft(b, 3), 79666);
    auto original = b.key();
    std::vector<Xiangqi::Move> moves;
    b.generate(moves);
    for (auto m : moves)
    {
        b.doMove(m);
        auto incremental = b.key();
        b.updateZobristKey();
        EXPECT_EQ(incremental, b.key());
        b.undoMove(m);
        EXPECT_EQ(original, b.key());
        EXPECT_FALSE(b.checked());
    }
}

TEST(XiangqiTest, FlyingGeneralsHorseLegAndCannonScreen)
{
    using namespace Xiangqi;
    Board b;
    b.g[9][4] = RD_SHUAI;
    b.g[0][4] = BK_JIANG;
    b.updateZobristKey();
    EXPECT_TRUE(b.checked());
    b.g[4][4] = RD_BING;
    EXPECT_FALSE(b.checked());
    std::vector<Move> moves;
    b.generate(moves);
    EXPECT_EQ(std::count_if(moves.begin(), moves.end(), [](Move m) {
        return m.sr == 4 && m.tc != 4;
    }), 0);
    b.g[7][3] = BK_MA;
    EXPECT_TRUE(b.checked());
    b.g[8][3] = RD_SHI;
    EXPECT_FALSE(b.checked());
    b.g[2][4] = BK_PAO;
    EXPECT_TRUE(b.checked());
}

TEST(XiangqiTest, StalemateIsALoss)
{
    using namespace Xiangqi;
    Board b;
    b.g[9][4] = RD_SHUAI;
    b.g[0][4] = BK_JIANG;
    b.g[1][3] = RD_JU;
    b.g[1][5] = RD_JU;
    b.g[2][4] = RD_BING;
    b.sideToMove = BLACK;
    b.updateZobristKey();
    std::vector<Move> replies;
    EXPECT_FALSE(b.generate(replies));
    EXPECT_FALSE(b.checked());
    EXPECT_LT(b.noMoves(false, 30000), 0);
}

TEST(XiangqiTest, SearchFindsMateWithoutAlteringPosition)
{
    using namespace Xiangqi;
    Board b;
    b.g[9][4] = RD_SHUAI;
    b.g[0][4] = BK_JIANG;
    b.g[2][4] = RD_BING;
    b.g[3][0] = RD_JU;
    b.updateZobristKey();
    auto key = b.key();
    BoardGames::Visits history{{key, 1}};
    Move best = BoardGames::Search<Board>(history).choose(b);
    EXPECT_EQ(b.key(), key);
    b.doMove(best);
    std::vector<Move> replies;
    EXPECT_FALSE(b.generate(replies));
    EXPECT_TRUE(b.checked());
}

TEST(ChessTest, WhiteOpeningsAreLegalAndVaryBetweenGames)
{
    std::mt19937 rng(12345);
    Chess::Move previous{};
    std::vector<Chess::Move> seen;
    for (int game = 0; game < 256; ++game)
    {
        Chess::Board board;
        auto move = Chess::chooseOpening(rng, previous);
        ASSERT_TRUE(allows(board, move));
        EXPECT_NE(move, previous);
        board.doMove(move);
        EXPECT_EQ(board.turn, Chess::Black);
        if (std::find(seen.begin(), seen.end(), move) == seen.end()) seen.push_back(move);
        previous = move;
    }
    EXPECT_EQ(seen.size(), 6u);
}

TEST(ChessTest, OpeningAndCastlingPerft)
{
    using namespace Chess;
    Board b;
    EXPECT_EQ(perft(b, 4), 197281);
    b.squares = {
        -Rook,0,0,0,-King,0,0,-Rook,
        -Pawn,0,-Pawn,-Pawn,-Queen,-Pawn,-Bishop,0,
        -Bishop,-Knight,0,0,-Pawn,-Knight,-Pawn,0,
        0,0,0,Pawn,Knight,0,0,0,
        0,-Pawn,0,0,Pawn,0,0,0,
        0,0,Knight,0,0,Queen,0,-Pawn,
        Pawn,Pawn,Pawn,Bishop,Bishop,Pawn,Pawn,Pawn,
        Rook,0,0,0,King,0,0,Rook
    };
    EXPECT_EQ(perft(b, 3), 97862);
}

TEST(ChessTest, CastlingThroughCheckAndLossOfRights)
{
    using namespace Chess;
    Board b = emptyChess();
    b.rights = WhiteShort | WhiteLong;
    b.squares[56] = b.squares[63] = Rook;
    b.squares[5] = -Rook;
    EXPECT_FALSE(allows(b, {60, 62}));
    EXPECT_TRUE(allows(b, {60, 58}));
    b.doMove({60, 58});
    EXPECT_EQ(b.squares[59], Rook);
    EXPECT_EQ(b.squares[56], 0);
    EXPECT_EQ(b.rights, 0);
}

TEST(ChessTest, EnPassantMustNotExposeKing)
{
    using namespace Chess;
    Board b = emptyChess();
    b.squares[28] = Pawn;
    b.squares[27] = -Pawn;
    b.squares[4] = -Rook;
    b.squares[0] = -King;
    b.ep = 19;
    EXPECT_FALSE(allows(b, {28, 19}));
    EXPECT_EQ(b.effectiveEp(), -1);
    b.squares[4] = 0;
    EXPECT_TRUE(allows(b, {28, 19}));
    EXPECT_EQ(b.effectiveEp(), 19);
    b.doMove({28, 19});
    EXPECT_EQ(b.squares[27], 0);
    EXPECT_EQ(b.squares[19], Pawn);
    EXPECT_EQ(b.ep, -1);
}

TEST(ChessTest, AllPromotionsAndDraws)
{
    using namespace Chess;
    Board b = emptyChess();
    EXPECT_TRUE(b.drawn());
    b.squares[8] = Pawn;
    EXPECT_FALSE(b.drawn());
    for (int p : {Queen, Rook, Bishop, Knight})
    {
        EXPECT_TRUE(allows(b, {8, 0, p}));
        Board promoted = b;
        promoted.doMove({8, 0, p});
        EXPECT_EQ(promoted.squares[0], p);
        EXPECT_EQ(promoted.drawn(), p == Bishop || p == Knight);
    }
    b.halfMoves = 100;
    EXPECT_TRUE(b.drawn());
}

TEST(ChessTest, FindsFoolsMateAndDistinguishesStalemate)
{
    using namespace Chess;
    Board b;
    b.doMove({53, 45});
    b.doMove({12, 28});
    b.doMove({54, 38});
    BoardGames::Visits history{{b.key(), 1}};
    Move move = BoardGames::Search<Board>(history).choose(b);
    EXPECT_EQ(move, (Move{3, 39}));
    b.doMove(move);
    std::vector<Move> moves;
    EXPECT_FALSE(b.generate(moves));
    EXPECT_TRUE(b.checked());
    b.squares.fill(0);
    b.squares[0] = King;
    b.squares[18] = -King;
    b.squares[17] = -Queen;
    EXPECT_FALSE(b.generate(moves));
    EXPECT_FALSE(b.checked());
}

TEST(ChessTest, PositionKeysIncludeRightsButIgnoreUnusableEnPassant)
{
    Chess::Board b;
    auto start = b.key();
    b.rights &= ~Chess::WhiteLong;
    EXPECT_NE(start, b.key());
    b.doMove({52, 36});
    auto afterE4 = b.key();
    b.ep = -1;
    EXPECT_EQ(afterE4, b.key());
    b.turn = Chess::White;
    EXPECT_NE(afterE4, b.key());
}

TEST(ChessTest, InterruptedSearchKeepsLegalFallback)
{
    Chess::Board b;
    BoardGames::Visits positions{{b.key(), 1}};
    BoardGames::Search<Chess::Board> search(positions);
    std::stop_source stop;
    stop.request_stop();
    EXPECT_TRUE(allows(b, search.choose(b, stop.get_token())));
    EXPECT_TRUE(allows(b, search.choose(b, {}, std::chrono::milliseconds(0))));
    EXPECT_EQ(positions.size(), 1u);
}

TEST(BoardLayoutTest, KeepsOuterPiecesAndHighlightsClearOfHeaderAndEdges)
{
    for (auto [width, height] : {std::pair{480, 500}, {645, 699}, {968, 1021}, {1290, 1398}, {980, 660}})
    {
        for (int headerHeight : {28, 42, 65})
        {
            BoardStyle::Header header;
            header.bounds = {8, 8, width - 8, headerHeight};
            for (auto [columns, rows] : {std::pair{9, 10}, {15, 15}, {8, 8}})
            {
                auto grid = header.grid(width, height, columns, rows, columns == 8);
                int margin = columns == 8 ? 24 : 12;
                EXPECT_GE(grid.left, margin);
                EXPECT_GE(grid.top - headerHeight, margin);
                EXPECT_GE(width - grid.left - grid.cell*columns, margin);
                EXPECT_GE(height - grid.top - grid.cell*rows, margin);
            }
        }
    }
}
