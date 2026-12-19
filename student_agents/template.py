
import ChessEngine_py
import random
import math


def evaluate_board(gs):
    """
    :param gs:  Game state
    :returns:   evaluated score of board
    ---------------------------------------------------------------------------
    actions:
    evaluate a score for the current positions of the pieces on the chess board
    """
    score = 111     # dummy value
    return score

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
        if is_maximizing_player:
            if gs.squareUnderAttack(gs.whiteKingLocation[0], gs.whiteKingLocation[1]):
                return (-99999 - depth), None
        else:
            if gs.squareUnderAttack(gs.blackKingLocation[0], gs.blackKingLocation[1]):
                return (99999 + depth), None
    if depth == 0:
        return evaluate_board(gs), None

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
        return min_val, best_move


class Agent:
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
        gs : Gamestate
             current state of the gameschon
        -------
        Returns: none
        """
        score      = None
        best_move  = None

        score, best_move = alphabeta(gs, self.currentDepth, -math.inf, math.inf, True)

        self.update_move(best_move, score, self.currentDepth)
