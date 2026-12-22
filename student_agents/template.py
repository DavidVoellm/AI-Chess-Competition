
import math

_PIECES = ["wp", "wN", "wR", "wQ", "wK", "bp", "bN", "bR", "bQ", "bK"]

_PIECE_VALUES = {
                "wp": 100, "wN": 320, "wR": 480, "wQ": 950, "wK": 20000,
                "bp": 100, "bN": 320, "bR": 480, "bQ": 950, "bK": 20000, "--": 0
}

_PST_PAWN = [     0,   0,   0,   0,   0,   0,
                 10,  15,  20,  20,  15,  10,
                 20,  20,  30,  30,  20,  20,
                 30,  30,  50,  50,  30,  30,
                 40,  50,  60,  60,  50,  40,
                 80,  80,  80,  80,  80,  80]

_PST_KNIGHT = [ -15, -10,  -5,  -5, -10, -15,
                -10,   0,  10,  10,   0, -10,
                  0,   5,  20,  20,   5,   0,
                  0,   5,  15,  15,   5,   0,
                -10,   0,  10,  10,   0, -10,
                -15, -10,  -5,  -5, -10, -15]

def evaluate_board(gs):
    """
    :param gs:  Game state
    :returns:   evaluated score of board
    ---------------------------------------------------------------------------
    actions:
    evaluates a score for the current positions of the pieces on the chess board
    using Position-Score-Tables for Knights and Pawns
    """
    score = 0
    for position, piece in enumerate(gs.board):
        if piece == '--':
            continue
        score += _PIECE_VALUES[piece]
        white_turn = True if piece[0] == 'w' else False

        if piece[1] == 'N':
            if white_turn:
                score += _PST_KNIGHT[position]
            else:
                score -= _PST_KNIGHT[35 - position]
        elif piece[1] == 'p':
            if white_turn:
                score += _PST_PAWN[position]
            else:
                score -= _PST_PAWN[35 - position]
    return score

def order_moves(gs, moves):
    """
    :param gs:
    :param moves:
    :return:        sorted list of moves, with capture moves at first positions
    """
    def capture_moves(move):
        pass
    return sorted(moves, key=capture_moves, reverse=True)

def alphabeta(gs, depth, alpha, beta, is_maximizing_player):
    """
    :param gs:      Game state
    :param depth:   search depth
    :param alpha:   to be maximized
    :param beta:    to be minimized
    :param is_maximizing_player:     player who wants to maximize his score
    :returns: score, best_move or None
    ---------------------------------------------------------------------------
    actions:
      - determines all valid moves first
      - in case there are no valid moves, return None (reason:check- or stalemate)
      - in case the search depth has been reached, the
        the function returns the evaluated score
      - minimax with alpha-beta pruning starts
    """
    validMoves = gs.getValidMoves()
    if not validMoves:
        if gs.checkForPinsAndChecks():
            if is_maximizing_player:
                return (-99999 - depth), None
            else:
                return (99999 + depth), None
        return 0, None                          # Stalemate

    if depth == 0:
        return evaluate_board(gs), None

    best_move = None
    if is_maximizing_player:
        max_val = -math.inf
        for move in validMoves:
            gs.makeMove(move)
            eval_score, _ = alphabeta(gs, depth - 1, alpha, beta, False)
            gs.undoMove()
            if eval_score > max_val:
                max_val = eval_score
                best_move = move
            alpha = max(alpha, eval_score)
            if beta <= alpha:
                break  # Beta-Cutoff
        return max_val, best_move
    else:
        min_val = math.inf
        for move in validMoves:
            gs.makeMove(move)
            eval_score, _ = alphabeta(gs, depth - 1, alpha, beta, True)
            gs.undoMove()
            if eval_score < min_val:
                min_val = eval_score
                best_move = move
            beta = min(beta, eval_score)
            if beta <= alpha:
                break  # Alpha-Cutoff
        print(f'best_move: {best_move}')
        return min_val, best_move

class Agent:
    """
    Player class
    ---------------------------------------------------------------------------
    ToDo's:
      - (dynamic) material value to be defined - example:
        Pawn:   100 (in endgame more, e.g. 200)
        Knight: 320
        Rook:   480
        Queen:  900
        King:   +inf (in endgame less, e.g. 2000)
      - Piece-Square table to be used for evaluation of a piece's position
        (changes in endgame --> 2 tables)
      - score calculation:
        sum(material + position)of white  -  sum(material + position)of black
      - move ordering to improve pruning
      - specialties:
          - structure of pawns (no isolated pawns - probably not that important,
            due to small board)
          - mobility --> the number of legal / valid moves
          - table storing already evaluated positions as hash values
            (table entries consists of: search depth, best move of current game state,
             flag (bound) telling whether the result was exact
             or an upper or lower reached limit,
             value / score of board situation resp. game state)
          - quiescence search avoiding the "horizon-effect"
    """
    def __init__(self):
        self.move_queue = None
        self.currentDepth = 4

    def get_move(self):
        move = None
        while not self.move_queue.empty():
            move = self.move_queue.get()
        return move

    def update_move(self, move, score, depth):
        """
        :param move: Object of class Move, like a list element of gamestate.getValidMoves()
        :param score: Integer; not really necessary, just for informative printing
        :param depth: Integer; not really necessary, just for informative printing
        :return:
        """
        self.move_queue.put([move, score, depth])

    def clear_queue(self, outer_queue):
        self.move_queue = outer_queue

    def findBestMove(self, gs):
        """
        Finds the best move on the board for a given color.
        Parameters
        ----------
        gs : Game state
        -------
        Returns: none
        """
        score      = None
        best_move  = None

        score, best_move = alphabeta(gs, self.currentDepth, -math.inf, math.inf, True)

        if best_move != None:
            self.update_move(best_move, score, self.currentDepth)
