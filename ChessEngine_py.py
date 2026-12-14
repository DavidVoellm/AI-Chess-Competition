# -*- coding: utf-8 -*-

import random


# Precomputed constants
_ORTHO_DIRS = ((-1, 0), (0, -1), (1, 0), (0, 1))
_DIAG_DIRS = ((-1, -1), (-1, 1), (1, -1), (1, 1))
_ALL_DIRS = _ORTHO_DIRS + _DIAG_DIRS
_KNIGHT_MOVES = ((-2, -1), (-2, 1), (-1, -2), (-1, 2), (1, -2), (1, 2), (2, -1), (2, 1))
_RC_TO_ROW = tuple(sq // 6 for sq in range(36))
_RC_TO_COL = tuple(sq % 6 for sq in range(36))

# Deterministic Zobrist keys for O(1) threefold repetition detection
_zrng = random.Random(0x5EED123456789ABC)
_ZOBRIST_PIECES = {
    piece: tuple(_zrng.getrandbits(64) for _ in range(36))
    for piece in (
        "wp",
        "wN",
        "wB",
        "wR",
        "wQ",
        "wK",
        "bp",
        "bN",
        "bB",
        "bR",
        "bQ",
        "bK",
    )
}
_ZOBRIST_SIDE = _zrng.getrandbits(64)


class CastleRights:
    """Stores the castling rights with __slots__ for fast attribute access."""

    __slots__ = ("wks", "bks", "wqs", "bqs")

    def __init__(self, wks, bks, wqs, bqs):
        self.wks = wks
        self.bks = bks
        self.wqs = wqs
        self.bqs = bqs


class Move:
    """Move object with __slots__ and fast internal constructor."""

    __slots__ = (
        "startRow",
        "startCol",
        "startRC",
        "endRow",
        "endCol",
        "endRC",
        "pieceMoved",
        "pieceCaptured",
        "moveID",
        "isPawnPromotion",
        "isCastleMove",
        "isCapture",
        "created_timestamp",
    )

    ranksToRows = {"1": 5, "2": 4, "3": 3, "4": 2, "5": 1, "6": 0}
    rowsToRanks = {v: k for k, v in ranksToRows.items()}
    filesToCols = {"a": 0, "b": 1, "c": 2, "d": 3, "e": 4, "f": 5}
    colsToFiles = {v: k for k, v in filesToCols.items()}

    def __init__(self, startSq, endSq, board):
        sr, sc = startSq
        er, ec = endSq
        src = sr * 6 + sc
        erc = er * 6 + ec

        self.startRow = sr
        self.startCol = sc
        self.startRC = src
        self.endRow = er
        self.endCol = ec
        self.endRC = erc

        pm = board[src]
        pc = board[erc]
        self.pieceMoved = pm
        self.pieceCaptured = pc
        self.moveID = sr * 1000 + sc * 100 + er * 10 + ec
        self.isPawnPromotion = (pm == "wp" and er == 0) or (pm == "bp" and er == 5)
        self.isCastleMove = pm[1] == "K" and abs(ec - sc) == 2
        self.isCapture = pc != "--"
        self.created_timestamp = ""

    @classmethod
    def _fast(cls, sr, sc, src, er, ec, erc, pm, pc, is_promo=False, is_castle=False):
        m = cls.__new__(cls)
        m.startRow = sr
        m.startCol = sc
        m.startRC = src
        m.endRow = er
        m.endCol = ec
        m.endRC = erc
        m.pieceMoved = pm
        m.pieceCaptured = pc
        m.moveID = sr * 1000 + sc * 100 + er * 10 + ec
        m.isPawnPromotion = is_promo
        m.isCastleMove = is_castle
        m.isCapture = pc != "--"
        m.created_timestamp = ""
        return m

    def __eq__(self, other):
        if other is None:
            return False
        return self.moveID == other.moveID

    def __hash__(self):
        return self.moveID

    def getRawMove(self):
        return ((self.startRow, self.startCol), (self.endRow, self.endCol))

    def getChessNotation(self):
        return self.getRankFile(self.startRow, self.startCol) + self.getRankFile(
            self.endRow, self.endCol
        )

    def getRankFile(self, r, c):
        return self.colsToFiles[c] + self.rowsToRanks[r]

    def __str__(self):
        if self.isCastleMove:
            return "O-O" + self.created_timestamp if self.endCol == 5 else "O-O-O"

        endSquare = self.getRankFile(self.endRow, self.endCol)
        if self.pieceMoved[1] == "p":
            if self.isCapture:
                return (
                    self.colsToFiles[self.startCol]
                    + "x"
                    + endSquare
                    + self.created_timestamp
                )
            return endSquare + self.created_timestamp

        moveString = self.pieceMoved[1]
        if self.isCapture:
            moveString += "x"
        return moveString + endSquare + self.created_timestamp


class GameState:
    """
    Stores all information about the current state of a 6x6 chess game,
    determines valid moves, and maintains the move log.
    """

    def __init__(self):
        # Los Alamos Chess:
        #"""
        self.board = ['bR', 'bN', 'bQ', 'bK', 'bN', 'bR',
                      'bp', 'bp', 'bp', 'bp', 'bp', 'bp',
                      '--', '--', '--', '--', '--', '--',
                      '--', '--', '--', '--', '--', '--',
                      'wp', 'wp', 'wp', 'wp', 'wp', 'wp',
                      'wR', 'wN', 'wQ', 'wK', 'wN', 'wR']
        #"""

        # simpler chess, no rooks:
        # self.board = ['bN', 'bB', 'bQ', 'bK', 'bB', 'bN',
        #               'bp', 'bp', 'bp', 'bp', 'bp', 'bp',
        #               '--', '--', '--', '--', '--', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', 'wp',
        #               'wN', 'wB', 'wQ', 'wK', 'wB', 'wN']

        # simpler chess, no knights:
        # self.board = ['bR', 'bB', 'bQ', 'bK', 'bB', 'bR',
        #               'bp', 'bp', 'bp', 'bp', 'bp', 'bp',
        #               '--', '--', '--', '--', '--', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', 'wp',
        #               'wR', 'wB', 'wQ', 'wK', 'wB', 'wR']

        # diana chess (default):
        """
        self.board = [
            "bR",
            "bB",
            "bN",
            "bK",
            "bB",
            "bR",
            "bp",
            "bp",
            "bp",
            "bp",
            "bp",
            "bp",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "--",
            "wp",
            "wp",
            "wp",
            "wp",
            "wp",
            "wp",
            "wR",
            "wB",
            "wN",
            "wK",
            "wB",
            "wR",
        ]
        """
        # test puzzles:
        # mate in 1 (white)
        # self.board = ['bR', 'bB', 'bN', 'bK', '--', '--',
        #               'bp', 'bp', 'bp', 'bp', 'bp', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', '--',
        #               'wR', 'wB', 'wN', 'wK', 'wB', 'wR']

        # mate in 1 (black)
        # self.board = ['bR', 'bB', 'bN', 'bK', 'bB', 'bR',
        #               'bp', 'bp', 'bp', 'bp', 'bp', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               '--', '--', 'bK', 'wp', 'wp', '--',
        #               'wp', 'wp', 'wp', 'wR', 'wp', '--',
        #               'wR', 'wB', 'wN', 'wK', '--', '--']

        # mate in 2 (white)
        # self.board = ['bR', 'bB', 'bN', 'bK', '--', '--',
        #               'bp', 'bp', 'bp', 'bp', 'bp', '--',
        #               '--', '--', '--', '--', 'bN', '--',
        #               '--', '--', '--', '--', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', 'wR',
        #               'wR', 'wB', 'wN', 'wK', 'wB', 'wR']

        # mate in 2 (black)
        # self.board = ['bR', 'bB', 'bN', 'bK', 'bB', 'bR',
        #               'bp', 'bp', 'bp', 'bp', 'bp', 'bR',
        #               '--', '--', 'bN', '--', '--', '--',
        #               '--', '--', 'bN', 'wp', 'wN', '--',
        #               'wp', 'wp', 'wp', 'bB', 'wp', '--',
        #               'wR', 'wB', 'wN', 'wK', '--', '--']

        # mate in 3 (white)
        # self.board = ['bN', 'bB', 'bN', 'bR', 'bK', 'bp',
        #               'bp', 'bp', 'bp', 'bp', 'bp', 'bp',
        #               'wN', '--', '--', '--', '--', '--',
        #               '--', 'wN', '--', 'wN', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', 'wp',
        #               'wR', 'wB', 'wN', 'wK', 'wB', 'wR']

        # mate in 3 (black)
        # self.board = ['bR', 'bB', 'bN', 'bK', 'bB', 'bR',
        #               'bp', 'bp', 'bp', 'bp', 'bp', 'bp',
        #               '--', 'bN', '--', 'bN', '--', '--',
        #               'bN', '--', '--', 'bN', '--', '--',
        #               'wp', 'wp', 'wp', 'wp', 'wp', 'wp',
        #               'wN', 'wB', 'wN', 'wR', 'wK', 'wR']

        self.moveFunctions = {
            "p": self.getPawnMoves,
            "R": self.getRookMoves,
            "N": self.getKnightMoves,
            "B": self.getBishopMoves,
            "K": self.getKingMoves,
            "Q": self.getQueenMoves,
        }
        self.whiteToMove = True
        self.dimension = 6
        self.above = -6
        self.under = 6
        self.left = -1
        self.right = 1
        self.moveLog = []

        try:
            wKL = self.board.index("wK")
            self.whiteKingLocation = (wKL // 6, wKL % 6)
            bKL = self.board.index("bK")
            self.blackKingLocation = (bKL // 6, bKL % 6)
        except ValueError as e:
            print("Both kings have to be present on the board!")
            raise e

        self.inCheck = False
        self.pins = {}
        self.checks = []

        wks = self.whiteKingLocation == (5, 3) and self.board[35] == "wR"
        bks = self.blackKingLocation == (0, 3) and self.board[5] == "bR"
        wqs = self.whiteKingLocation == (5, 3) and self.board[30] == "wR"
        bqs = self.blackKingLocation == (0, 3) and self.board[0] == "bR"
        self.currentCastlingRight = CastleRights(wks, bks, wqs, bqs)
        self.castleRightsLog = [(wks, bks, wqs, bqs)]

        self.checkMate = False
        self.staleMate = False
        self.draw = False
        self.threefold = False
        self.illegal_move_done = False
        self.game_log = {}

        # Fast incremental counters / Zobrist hash (replaces set(board) & tuple(board))
        self.piece_count = 0
        zhash = 0
        for sq, piece in enumerate(self.board):
            if piece != "--":
                self.piece_count += 1
                zhash ^= _ZOBRIST_PIECES[piece][sq]
        self.zobrist_hash = zhash
        self._hash_log = []

    def __str__(self):
        return (
            "\n".join(" ".join(self.board[r * 6 : (r + 1) * 6]) for r in range(6))
            + "\n"
        )

    # -----------------------------------------------------------------------
    # Make / Undo Move (no deepcopy, no tuple(board), no set(board))
    # -----------------------------------------------------------------------
    def makeMove(self, move):
        """Makes the move on the board."""
        board = self.board
        src = move.startRC
        erc = move.endRC
        pm = move.pieceMoved
        pc = move.pieceCaptured

        zhash = self.zobrist_hash
        self._hash_log.append(zhash)
        zhash ^= _ZOBRIST_SIDE ^ _ZOBRIST_PIECES[pm][src]

        board[src] = "--"

        if move.isCastleMove:
            rook = pm[0] + "R"
            if move.endCol - move.startCol == 2:  # kingside castle
                board[erc - 1] = rook
                board[erc] = pm
                zhash ^= (
                    _ZOBRIST_PIECES[pm][erc]
                    ^ _ZOBRIST_PIECES[rook][erc]
                    ^ _ZOBRIST_PIECES[rook][erc - 1]
                )
            else:  # queenside castle
                board[erc] = pm
                board[erc + 1] = rook
                board[erc - 1] = "--"
                zhash ^= (
                    _ZOBRIST_PIECES[pm][erc]
                    ^ _ZOBRIST_PIECES[rook][erc - 1]
                    ^ _ZOBRIST_PIECES[rook][erc + 1]
                )
        else:
            if pc != "--":
                self.piece_count -= 1
                zhash ^= _ZOBRIST_PIECES[pc][erc]

            if move.isPawnPromotion:
                promoted = pm[0] + "R"
                board[erc] = promoted
                zhash ^= _ZOBRIST_PIECES[promoted][erc]
            else:
                board[erc] = pm
                zhash ^= _ZOBRIST_PIECES[pm][erc]

        self.zobrist_hash = zhash
        self.moveLog.append(move)
        self.whiteToMove = not self.whiteToMove

        # Update king location
        if pm == "wK":
            self.whiteKingLocation = (move.endRow, move.endCol)
        elif pm == "bK":
            self.blackKingLocation = (move.endRow, move.endCol)

        # Update castling rights (store lightweight 4-tuple instead of copying objects)
        self.updateCastleRights(move)
        cr = self.currentCastlingRight
        self.castleRightsLog.append((cr.wks, cr.bks, cr.wqs, cr.bqs))

        # Threefold repetition in O(1) via Zobrist hash
        cnt = self.game_log.get(zhash, 0) + 1
        self.game_log[zhash] = cnt
        if cnt == 3:
            self.threefold = True

        # Draw by insufficient material (only the two kings left)
        self.draw = self.piece_count == 2

    def undoMove(self):
        """Undoes the last move without deepcopy."""
        if not self.moveLog:
            return

        move = self.moveLog.pop()
        self.game_log[self.zobrist_hash] -= 1
        self.zobrist_hash = self._hash_log.pop()

        board = self.board
        src = move.startRC
        erc = move.endRC
        pm = move.pieceMoved
        pc = move.pieceCaptured

        board[src] = pm
        board[erc] = pc
        self.whiteToMove = not self.whiteToMove

        if move.isCastleMove:
            if move.endCol - move.startCol == 2:  # kingside
                board[erc] = board[erc - 1]
                board[erc - 1] = "--"
            else:  # queenside
                board[erc - 1] = board[erc + 1]
                board[erc + 1] = "--"
        elif pc != "--":
            self.piece_count += 1

        # Restore king location
        if pm == "wK":
            self.whiteKingLocation = (move.startRow, move.startCol)
        elif pm == "bK":
            self.blackKingLocation = (move.startRow, move.startCol)

        # Restore castling rights in-place (no deepcopy)
        self.castleRightsLog.pop()
        wks, bks, wqs, bqs = self.castleRightsLog[-1]
        cr = self.currentCastlingRight
        cr.wks = wks
        cr.bks = bks
        cr.wqs = wqs
        cr.bqs = bqs

        self.checkMate = False
        self.staleMate = False
        self.draw = False
        self.threefold = False

    def updateCastleRights(self, move):
        """Updates castling rights given the move."""
        cr = self.currentCastlingRight
        pm = move.pieceMoved
        pc = move.pieceCaptured

        if pm == "wK":
            cr.wks = False
            cr.wqs = False
        elif pm == "bK":
            cr.bks = False
            cr.bqs = False
        elif pm == "wR":
            if move.startRow == 5:
                if move.startCol == 0:
                    cr.wqs = False
                elif move.startCol == 5:
                    cr.wks = False
        elif pm == "bR":
            if move.startRow == 0:
                if move.startCol == 0:
                    cr.bqs = False
                elif move.startCol == 5:
                    cr.bks = False

        if pc == "wR":
            if move.endRow == 5:
                if move.endCol == 0:
                    cr.wqs = False
                elif move.endCol == 5:
                    cr.wks = False
        elif pc == "bR":
            if move.endRow == 0:
                if move.endCol == 0:
                    cr.bqs = False
                elif move.endCol == 5:
                    cr.bks = False

    # -----------------------------------------------------------------------
    # Fast attack & pin/check detection
    # -----------------------------------------------------------------------
    def _isSquareAttacked(self, r, c, enemyColor):
        """
        Checks directly outward from (r, c) whether any piece of enemyColor attacks it.
        Ignores allied king so it can be used directly for king-move safety checks.
        """
        board = self.board
        allyKing = "wK" if enemyColor == "b" else "bK"

        # 1. Pawn attacks
        pawn_r = r - 1 if enemyColor == "b" else r + 1
        if 0 <= pawn_r < 6:
            ep = enemyColor + "p"
            base = pawn_r * 6
            if c > 0 and board[base + c - 1] == ep:
                return True
            if c < 5 and board[base + c + 1] == ep:
                return True

        # 2. Knight attacks
        en = enemyColor + "N"
        for dr, dc in _KNIGHT_MOVES:
            nr = r + dr
            nc = c + dc
            if 0 <= nr < 6 and 0 <= nc < 6 and board[nr * 6 + nc] == en:
                return True

        # 3. Orthogonal rays (Rook, Queen, King at dist 1)
        for dr, dc in _ORTHO_DIRS:
            nr = r + dr
            nc = c + dc
            dist = 1
            while 0 <= nr < 6 and 0 <= nc < 6:
                piece = board[nr * 6 + nc]
                if piece != "--" and piece != allyKing:
                    if piece[0] == enemyColor:
                        t = piece[1]
                        if t == "R" or t == "Q" or (dist == 1 and t == "K"):
                            return True
                    break
                nr += dr
                nc += dc
                dist += 1

        # 4. Diagonal rays (Bishop, Queen, King at dist 1)
        for dr, dc in _DIAG_DIRS:
            nr = r + dr
            nc = c + dc
            dist = 1
            while 0 <= nr < 6 and 0 <= nc < 6:
                piece = board[nr * 6 + nc]
                if piece != "--" and piece != allyKing:
                    if piece[0] == enemyColor:
                        t = piece[1]
                        if t == "B" or t == "Q" or (dist == 1 and t == "K"):
                            return True
                    break
                nr += dr
                nc += dc
                dist += 1

        return False

    def squareUnderAttack(self, r, c):
        """Determines if enemy can attack the square (r, c)."""
        return self._isSquareAttacked(r, c, "b" if self.whiteToMove else "w")

    def checkForPinsAndChecks(self):
        """Checks for pins and checks from the active king's square."""
        pins = {}
        checks = []
        inCheck = False
        board = self.board

        if self.whiteToMove:
            enemyColor = "b"
            allyColor = "w"
            startRow, startCol = self.whiteKingLocation
        else:
            enemyColor = "w"
            allyColor = "b"
            startRow, startCol = self.blackKingLocation

        for j, (dr, dc) in enumerate(_ALL_DIRS):
            possiblePin = None
            endRow = startRow + dr
            endCol = startCol + dc
            i = 1
            while 0 <= endRow < 6 and 0 <= endCol < 6:
                endPiece = board[endRow * 6 + endCol]
                if endPiece != "--":
                    c0 = endPiece[0]
                    if c0 == allyColor and endPiece[1] != "K":
                        if possiblePin is None:
                            possiblePin = (endRow, endCol)
                        else:
                            break
                    elif c0 == enemyColor:
                        typus = endPiece[1]
                        if (
                            (j < 4 and typus == "R")
                            or (j >= 4 and typus == "B")
                            or (
                                i == 1
                                and typus == "p"
                                and (
                                    (enemyColor == "w" and j >= 6)
                                    or (enemyColor == "b" and 4 <= j <= 5)
                                )
                            )
                            or (typus == "Q")
                            or (i == 1 and typus == "K")
                        ):
                            if possiblePin is None:
                                inCheck = True
                                checks.append((endRow, endCol, dr, dc))
                            else:
                                pins[possiblePin] = (dr, dc)
                            break
                        else:
                            break
                endRow += dr
                endCol += dc
                i += 1

        en = enemyColor + "N"
        for dr, dc in _KNIGHT_MOVES:
            endRow = startRow + dr
            endCol = startCol + dc
            if 0 <= endRow < 6 and 0 <= endCol < 6:
                if board[endRow * 6 + endCol] == en:
                    inCheck = True
                    checks.append((endRow, endCol, dr, dc))

        return inCheck, pins, checks

    # -----------------------------------------------------------------------
    # Move Generation
    # -----------------------------------------------------------------------
    def getValidMoves(self, shuffle=False):
        """All legal moves considering checks, pins, and castling."""
        self.inCheck, self.pins, self.checks = self.checkForPinsAndChecks()
        if self.whiteToMove:
            kingRow, kingCol = self.whiteKingLocation
        else:
            kingRow, kingCol = self.blackKingLocation

        if self.inCheck:
            if len(self.checks) == 1:
                moves = self.getAllPossibleMoves()
                checkRow, checkCol, cdr, cdc = self.checks[0]
                pieceChecking = self.board[checkRow * 6 + checkCol]
                if pieceChecking[1] == "N":
                    validSquares = {(checkRow, checkCol)}
                else:
                    validSquares = set()
                    r, c = kingRow + cdr, kingCol + cdc
                    while True:
                        validSquares.add((r, c))
                        if r == checkRow and c == checkCol:
                            break
                        r += cdr
                        c += cdc
                # O(n) filtering instead of O(n^2) moves.remove()
                moves = [
                    m
                    for m in moves
                    if m.pieceMoved[1] == "K" or (m.endRow, m.endCol) in validSquares
                ]
            else:
                moves = []
                self.getKingMoves(kingRow, kingCol, moves)

            if not moves:
                self.checkMate = True
        else:
            moves = self.getAllPossibleMoves()
            self.getCastleMoves(kingRow, kingCol, moves)

        if not moves and not self.checkMate:
            self.staleMate = True

        if shuffle:
            random.shuffle(moves)

        return moves

    def getAllPossibleMoves(self):
        """All moves without considering checks (respecting pins)."""
        moves = []
        turnColor = "w" if self.whiteToMove else "b"
        moveFuncs = self.moveFunctions
        for rc, piece in enumerate(self.board):
            if piece[0] == turnColor:
                moveFuncs[piece[1]](_RC_TO_ROW[rc], _RC_TO_COL[rc], moves)
        return moves

    def getPawnMoves(self, r, c, moves):
        rc = r * 6 + c
        board = self.board
        pinDir = self.pins.get((r, c))
        append = moves.append
        mk = Move._fast

        if self.whiteToMove:
            moveAmount = -1
            moveAmountl = -6
            enemyColor = "b"
            pm = "wp"
            promoRow = 0
        else:
            moveAmount = 1
            moveAmountl = 6
            enemyColor = "w"
            pm = "bp"
            promoRow = 5

        nr = r + moveAmount
        is_promo = nr == promoRow
        target_rc = rc + moveAmountl

        if board[target_rc] == "--":
            if (
                pinDir is None
                or pinDir == (moveAmount, 0)
                or pinDir == (-moveAmount, 0)
            ):
                append(mk(r, c, rc, nr, c, target_rc, pm, "--", is_promo, False))

        if c > 0:
            if pinDir is None or pinDir == (moveAmount, -1):
                cap_rc = target_rc - 1
                cap = board[cap_rc]
                if cap[0] == enemyColor:
                    append(mk(r, c, rc, nr, c - 1, cap_rc, pm, cap, is_promo, False))

        if c < 5:
            if pinDir is None or pinDir == (moveAmount, 1):
                cap_rc = target_rc + 1
                cap = board[cap_rc]
                if cap[0] == enemyColor:
                    append(mk(r, c, rc, nr, c + 1, cap_rc, pm, cap, is_promo, False))

    def getRookMoves(self, r, c, moves):
        rc = r * 6 + c
        board = self.board
        pm = board[rc]
        pinDir = self.pins.get((r, c))
        enemyColor = "b" if self.whiteToMove else "w"
        append = moves.append
        mk = Move._fast

        for dr, dc in _ORTHO_DIRS:
            if pinDir is not None and pinDir != (dr, dc) and pinDir != (-dr, -dc):
                continue
            nr = r + dr
            nc = c + dc
            while 0 <= nr < 6 and 0 <= nc < 6:
                endRC = nr * 6 + nc
                endPiece = board[endRC]
                if endPiece == "--":
                    append(mk(r, c, rc, nr, nc, endRC, pm, "--"))
                elif endPiece[0] == enemyColor:
                    append(mk(r, c, rc, nr, nc, endRC, pm, endPiece))
                    break
                else:
                    break
                nr += dr
                nc += dc

    def getKnightMoves(self, r, c, moves):
        if (r, c) in self.pins:
            return
        rc = r * 6 + c
        board = self.board
        pm = board[rc]
        allyColor = "w" if self.whiteToMove else "b"
        append = moves.append
        mk = Move._fast

        for dr, dc in _KNIGHT_MOVES:
            nr = r + dr
            nc = c + dc
            if 0 <= nr < 6 and 0 <= nc < 6:
                endRC = nr * 6 + nc
                endPiece = board[endRC]
                if endPiece[0] != allyColor:
                    append(mk(r, c, rc, nr, nc, endRC, pm, endPiece))

    def getBishopMoves(self, r, c, moves):
        rc = r * 6 + c
        board = self.board
        pm = board[rc]
        pinDir = self.pins.get((r, c))
        enemyColor = "b" if self.whiteToMove else "w"
        append = moves.append
        mk = Move._fast

        for dr, dc in _DIAG_DIRS:
            if pinDir is not None and pinDir != (dr, dc) and pinDir != (-dr, -dc):
                continue
            nr = r + dr
            nc = c + dc
            while 0 <= nr < 6 and 0 <= nc < 6:
                endRC = nr * 6 + nc
                endPiece = board[endRC]
                if endPiece == "--":
                    append(mk(r, c, rc, nr, nc, endRC, pm, "--"))
                elif endPiece[0] == enemyColor:
                    append(mk(r, c, rc, nr, nc, endRC, pm, endPiece))
                    break
                else:
                    break
                nr += dr
                nc += dc

    def getQueenMoves(self, r, c, moves):
        self.getRookMoves(r, c, moves)
        self.getBishopMoves(r, c, moves)

    def getKingMoves(self, r, c, moves):
        rc = r * 6 + c
        board = self.board
        pm = board[rc]
        if self.whiteToMove:
            allyColor, enemyColor = "w", "b"
        else:
            allyColor, enemyColor = "b", "w"

        append = moves.append
        mk = Move._fast
        is_att = self._isSquareAttacked

        for dr, dc in _ALL_DIRS:
            nr = r + dr
            nc = c + dc
            if 0 <= nr < 6 and 0 <= nc < 6:
                endRC = nr * 6 + nc
                endPiece = board[endRC]
                if endPiece[0] != allyColor:
                    if not is_att(nr, nc, enemyColor):
                        append(mk(r, c, rc, nr, nc, endRC, pm, endPiece))

    def getCastleMoves(self, r, c, moves):
        cr = self.currentCastlingRight
        if (self.whiteToMove and cr.wks and self.whiteKingLocation[1] == 3) or (
            not self.whiteToMove and cr.bks and self.blackKingLocation[1] == 3
        ):
            self.getKingsideCastleMoves(r, c, moves)
        if (self.whiteToMove and cr.wqs) or (not self.whiteToMove and cr.bqs):
            self.getQueensideCastleMoves(r, c, moves)

    def getKingsideCastleMoves(self, r, c, moves):
        rc = r * 6 + c
        enemyColor = "b" if self.whiteToMove else "w"
        if self.board[rc + 1] == "--":
            if not self._isSquareAttacked(
                r, c + 1, enemyColor
            ) and not self._isSquareAttacked(r, c + 2, enemyColor):
                moves.append(
                    Move._fast(
                        r,
                        c,
                        rc,
                        r,
                        c + 2,
                        rc + 2,
                        self.board[rc],
                        self.board[rc + 2],
                        False,
                        True,
                    )
                )

    def getQueensideCastleMoves(self, r, c, moves):
        rc = r * 6 + c
        enemyColor = "b" if self.whiteToMove else "w"
        if self.board[rc - 1] == "--" and self.board[rc - 2] == "--":
            if not self._isSquareAttacked(
                r, c - 1, enemyColor
            ) and not self._isSquareAttacked(r, c - 2, enemyColor):
                moves.append(
                    Move._fast(
                        r, c, rc, r, c - 2, rc - 2, self.board[rc], "--", False, True
                    )
                )
