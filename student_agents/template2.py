import random
from ChessEngine_py import GameState
import math

PIECE_VALUES = {'R':5, 'N':3, 'B':3, 'Q':8, 'K':20, 'p':1, '-':0}
PIECE_VALUES = {'R':4, 'N':3, 'B':3, 'Q':6, 'K':20, 'p':1, '-':0} # modified to match field

class Agent:
    def __init__(self):
        self.move_queue = None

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

    def findBestMove(self, gs: GameState):
        """
        Parameters
        ----------
        gs : Gamestate
            current state of the game
        Returns
        -------
        none

        """
        print("score in beginning: ", self.evaluate_board(gs, "max"))
        # TODO
        depth = 3
        centeredness = 100
        #self.get_best_move_minimax(gs)
        self.get_best_move_alphabeta(gs, depth, centeredness)
        #self.update_move(self.get_best_move_minimax(gs), 2, 3)

    # Alpha Beta Minimax
    def get_best_move_minimax(self, gamestate: GameState, depth = 4):
        """Choose the best column move for the current player using plain minimax."""
        valid_moves = gamestate.getValidMoves()
        self.node_counter_minimax = 1

        # TODO:
        # - Initialize best_score to -inf and best_move to valid_moves[0].
        # - Loop over valid_moves and simulate each move for self.player via self.simulate_move(...).
        # - Call self.minimize_minimax(new_game, self.depth - 1).
        # - Update best_score and best_move whenever a higher score is found, then return best_move.
        # - Print self.node_counter_minimax before returning best_move.

        best_score = - float('inf') # score is the min_value
        best_move = valid_moves[0] # # len must be >0 (or it would be checkmate/draw)
        for move in valid_moves:
            self.simulate_move(gamestate, move)
            score = self.minimize_minimax(gamestate, depth-1)
            if score>best_score:
                best_score = score
                best_move = move
            
            gamestate.undoMove()
        print("node_counter_minimax", self.node_counter_minimax)
        self.update_move(best_move, best_score,depth)
        return best_move

    def maximize_minimax(self, gamestate: GameState, depth):
        """Evaluate a MAX node using plain minimax."""
        valid_moves = gamestate.getValidMoves() # this also checks for checkmate (so needs to be first)
        # TODO: update node counter
        self.node_counter_minimax +=1
        if gamestate.checkMate:
            return self.evaluate_board(gamestate, "max") # return max(1, depth) * self.evaluate_board(gamestate)
        if depth == 0 or gamestate.draw or gamestate.staleMate:
            return self.evaluate_board(gamestate, "max")

        # TODO:
        # - Set max_eval to -inf and iterate over self.get_valid_moves(gamestate).
        # - Simulate self.player's move with self.simulate_move(...) and call self.minimize_minimax(...).
        # - Update max_eval with the maximum value found and return max_eval.
        max_eval = - float("inf")
        
        for move in valid_moves: # len cant be 0 then it would be draw or checkmate
            self.simulate_move(gamestate,move)
            max_eval = max(max_eval, self.minimize_minimax(gamestate, depth-1)) # For now it is ignored which action had the good result
            gamestate.undoMove()
        return max_eval

    def minimize_minimax(self, gamestate: GameState, depth):
        """Evaluate a MIN node using plain minimax."""
        valid_moves = gamestate.getValidMoves() # this also checks for checkmate (so needs to be first)
        # TODO: update node counter
        self.node_counter_minimax +=1
        if gamestate.checkMate:
            print("checkmate: ",self.evaluate_board(gamestate, "min"))
            return self.evaluate_board(gamestate, "min") # return max(1, depth) * self.evaluate_board(gamestate)
        if depth == 0 or gamestate.draw or gamestate.staleMate:
            return self.evaluate_board(gamestate, "min")

        # TODO:
        # - Set min_eval to +inf and iterate over self.get_valid_moves(gamestate).
        # - Simulate self.opponent's move with self.simulate_move(...) and call self.maximize_minimax(...).
        # - Update min_eval with the minimum value found and return min_eval.
        pass
        min_eval = + float("inf")
        if len(valid_moves) == 0: 
            min_eval = 0 
        for move in valid_moves: # len cant be 0 then it would be draw or checkmate
            self.simulate_move(gamestate,move)
            min_eval = min(min_eval, self.maximize_minimax(gamestate, depth-1)) # For now it is ignored which action had the good result
            gamestate.undoMove()
        return min_eval
    
    def get_best_move_alphabeta(self, gamestate: GameState, depth = 3, centeredness = 0.3):
        """Choose the best column move for the current player using alpha-beta pruning."""
        self.node_counter_alpha_beta = 1
        valid_moves = gamestate.getValidMoves()
        # TODO:
        # - Initialize best_score to -inf and best_move to valid_moves[0].
        # - Loop over valid_moves and simulate each move for self.player via self.simulate_move(...).
        # - Call self.minimize_alphabeta(new_gamestate, self.depth - 1, float('-inf'), float('inf')).
        # - Update best_score and best_move whenever a higher score is found, then return best_move.
        # - Print self.node_counter_alpha_beta before returning best_move
        best_score = - float('inf') # score is the min_value
        best_move = valid_moves[0] # # len must be >0 (or it would be checkmate/draw)
        for move in valid_moves:
            self.simulate_move(gamestate, move)
            score = self.minimize_alphabeta(gamestate, depth-1,float('-inf'), float('inf'), centeredness)
            if score>best_score:
                best_score = score
                best_move = move
            gamestate.undoMove()
        print("node_counter_alpha_beta", self.node_counter_alpha_beta)
        self.update_move(best_move, best_score,depth)
        return best_move

    def maximize_alphabeta(self, gamestate: GameState, depth, alpha, beta, centeredness):
        """Evaluate a MAX node with alpha-beta pruning."""
        valid_moves = gamestate.getValidMoves() # this also checks for checkmate (so needs to be first)
        # TODO: update node counter
        self.node_counter_alpha_beta +=1
        if gamestate.checkMate:
            return self.evaluate_board(gamestate, "max", centeredness) # return max(1, depth) * self.evaluate_board(gamestate)
        if depth == 0 or gamestate.draw or gamestate.staleMate:
            return self.evaluate_board(gamestate, "max", centeredness)

        # TODO:
        # - Set max_eval to -inf and iterate over self.get_valid_moves(gamestate).
        # - Simulate self.player's move with self.simulate_move(...) and call self.minimize_alphabeta(...).
        # - Update max_eval and alpha.
        # - Break (prune) if beta <= alpha, then return max_eval.
        max_eval = - float("inf")
        
        for move in valid_moves: # len cant be 0 then it would be draw or checkmate
            self.simulate_move(gamestate,move)
            max_eval = max(max_eval, self.minimize_alphabeta(gamestate, depth-1, alpha, beta, centeredness)) # For now it is ignored which action had the good result
            if max_eval >= beta: 
                gamestate.undoMove()
                return max_eval
            alpha = max(alpha, max_eval)
            gamestate.undoMove()
        return max_eval

    def minimize_alphabeta(self, gamestate: GameState, depth, alpha, beta, centeredness):
        """Evaluate a MIN node with alpha-beta pruning."""
        valid_moves = gamestate.getValidMoves() # this also checks for checkmate (so needs to be first)
        # TODO: update node counter
        self.node_counter_alpha_beta +=1
        if gamestate.checkMate:
            return self.evaluate_board(gamestate, "min", centeredness) # return max(1, depth) * self.evaluate_board(gamestate)
        if depth == 0 or gamestate.draw or gamestate.staleMate:
            return self.evaluate_board(gamestate, "min", centeredness)

        # TODO:
        # - Set min_eval to +inf and iterate over self.get_valid_moves(gamestate).
        # - Simulate self.opponent's move with self.simulate_move(...) and call self.maximize_alphabeta(...).
        # - Update min_eval and beta.
        # - Break (prune) if beta <= alpha, then return min_eval.
        min_eval = float("inf")
        
        for move in valid_moves: # len cant be 0 then it would be draw or checkmate
            self.simulate_move(gamestate,move)
            min_eval = min(min_eval, self.maximize_alphabeta(gamestate, depth-1, alpha, beta, centeredness)) # For now it is ignored which action had the good result
            if min_eval <= alpha: 
                gamestate.undoMove()
                return min_eval
            beta = min(beta, min_eval)
            gamestate.undoMove()
        try:
            min_eval = min_eval
        except Exception:
            print(min_eval, valid_moves, alpha, beta)
        return min_eval

    def simulate_move(self, gamestate: GameState, move):
        """Return a new ConnectFour instance with a piece dropped into column."""
        #new_gamestate = GameState()
        gamestate.makeMove(move)
        #new_gamestate.board = [row[:] for row in gamestate.board]
        #new_gamestate.makeMove(move)
        
        return gamestate

    def evaluate_board(self, gamestate: GameState, player, centeredness:float = 0.3):
        """Score the board heuristically from self.player's point of view."""
        if gamestate.checkMate:
            if player == "min":
                return int(1e6)
            if player == "max":
                return -int(1e6)
        if gamestate.draw:
            score = 0
        score = 0
        score += (-1 if player=="min" else 1) * self.evalute_by_piece_type(gamestate)
        #score += 0.1*(-1 if player=="min" else 1) * self.evalute_by_piece_attacks(gamestate)
        score += centeredness*(-1 if player=="min" else 1) * self.evalute_by_piece_centeredness(gamestate)
        return score

    def evalute_by_piece_type(self, gamestate: GameState):
            score = 0
            for field in gamestate.board:
                color = (2*int(field[0] == "w")-1) # 1 for white -1 for black # - will be counted as black but multiplied by 0 by PIECE_VALUES
                piece = field[1]
                value = color * PIECE_VALUES[piece]
                score += value
            if not gamestate.whiteToMove: score *= -1 
            return score
    def evalute_by_piece_attacks(self, gamestate: GameState):
            score = 0
            for field in gamestate.board:
                color = (2*int(field[0] == "w")-1) # 1 for white -1 for black # - will be counted as black but multiplied by 0 by PIECE_VALUES
                piece = field[1]
                value = color * PIECE_VALUES[piece]
                score += value
            if not gamestate.whiteToMove: score *= -1 
            return score
    def evalute_by_piece_centeredness(self, gamestate: GameState):
            score = 0
            for i in range (len(gamestate.board)):
                field = gamestate.board[i]
                if field == "--":continue
                color = (2*int(field[0] == "w")-1) # 1 for white -1 for black # - will be counted as black but multiplied by 0 by PIECE_VALUES
                pos_x, pos_y = i%6, int(i/6)
                #pos_value = 2.5 + min(-abs(2.5 - pos_x), -abs(2.5 - pos_y))
                pos_value = round(3.5 - math.dist((2.5,2.5),(pos_x, pos_y)),3)

                value = color * pos_value
                score += value
            if not gamestate.whiteToMove: score *= -1 
            return score


    def evaluate_window(self, window):
        """Evaluate a 4-slot line segment."""
        score = 0
        opp_player = "O" if self.player == "X" else "X"

        if window.count(self.player) == 4:
            score += 100
        elif window.count(self.player) == 3 and window.count(" ") == 1:
            score += 5
        elif window.count(self.player) == 2 and window.count(" ") == 2:
            score += 2

        if window.count(opp_player) == 3 and window.count(" ") == 1:
            score -= 4

        return score
