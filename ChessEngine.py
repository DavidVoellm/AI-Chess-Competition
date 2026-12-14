# -*- coding: utf-8 -*-
"""
Drop-in replacement for the original ChessEngine.py.

The game logic now lives in a C++ extension (native/, module `_chessfast`).  If the extension has not
been built (or CHESS_ENGINE=python is set) this module transparently falls back to the original
pure-Python implementation, kept unchanged in ChessEngine_py.py.

Build the extension once with:   python setup.py build_ext --inplace
"""
import os

_native = None
if os.environ.get('CHESS_ENGINE', '').lower() != 'python':
    try:
        import _chessfast as _native
    except ImportError:
        _native = None

if _native is None:
    from ChessEngine_py import *                      # noqa: F401,F403
    from ChessEngine_py import GameState, Move, CastleRights   # noqa: F401
    NATIVE = False
else:
    NATIVE = True

    class CastleRights:
        """Holds the castle rights (same fields as the original)."""

        def __init__(self, wks, bks, wqs, bqs):
            self.wks = wks
            self.bks = bks
            self.wqs = wqs
            self.bqs = bqs

        def __repr__(self):
            return f"CastleRights(wks={self.wks}, bks={self.bks}, wqs={self.wqs}, bqs={self.bqs})"

    class Move(_native._MoveBase):
        """A move.  Immutable; identical moves share one object.  Attributes (startRow, endRC, pieceMoved,
        pieceCaptured, moveID, isPawnPromotion, isCastleMove, isCapture, ...) come from the native base."""
        __slots__ = ()

        ranksToRows = {"1": 5, "2": 4, "3": 3, "4": 2, "5": 1, "6": 0}
        rowsToRanks = {v: k for k, v in ranksToRows.items()}
        filesToCols = {"a": 0, "b": 1, "c": 2, "d": 3, "e": 4, "f": 5}
        colsToFiles = {v: k for k, v in filesToCols.items()}

        def getRawMove(self):
            return ((self.startRow, self.startCol), (self.endRow, self.endCol))

        def getChessNotation(self):
            return self.getRankFile(self.startRow, self.startCol) + self.getRankFile(self.endRow, self.endCol)

        def getRankFile(self, r, c):
            return self.colsToFiles[c] + self.rowsToRanks[r]

        def __repr__(self):
            return f"Move({self.getChessNotation()})"

        def __str__(self):
            if self.isCastleMove:
                return "O-O" if self.endCol == 5 else "O-O-O"
            endSquare = self.getRankFile(self.endRow, self.endCol)
            if self.pieceMoved[1] == "p":
                if self.isCapture:
                    return self.colsToFiles[self.startCol] + "x" + endSquare
                return endSquare
            moveString = self.pieceMoved[1]
            if self.isCapture:
                moveString += "x"
            return moveString + endSquare

    class GameState(_native._GameStateBase):
        """Native game state.  See the original docstring in ChessEngine_py.py; the public API is identical.
        Extra: perft(depth, threads=1, hashed=False), divide(depth)."""
        dimension = 6
        above = -6
        under = 6
        left = -1
        right = 1

    _native._register(Move, CastleRights)
    seed = _native.seed
