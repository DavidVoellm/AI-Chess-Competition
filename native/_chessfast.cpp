#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <new>
#include <string>
#include "chess_core.hpp"

using namespace dc;

// shared helpers
static PyObject* g_pstr[16];   // piece code -> interned str ("--", "wp", ...)
static const char* PNAMES[16] = {"--", "wp", "wN", "wB", "wR", "wQ", "wK", nullptr,
                                 nullptr, "bp", "bN", "bB", "bR", "bQ", "bK", nullptr};
static PyObject* g_castle_cls = nullptr;

static int piece_from_str(PyObject* o) {
    if (!PyUnicode_Check(o) || PyUnicode_GET_LENGTH(o) != 2) {
        PyErr_SetString(PyExc_ValueError, "a piece must be a 2-character string such as 'wK', 'bp' or '--'");
        return -1;
    }
    const Py_UCS4 a = PyUnicode_READ_CHAR(o, 0), c = PyUnicode_READ_CHAR(o, 1);
    if (a == '-' && c == '-') return 0;
    const int col = a == 'w' ? 0 : a == 'b' ? 8 : -1;
    const int t = c == 'p' ? PAWN : c == 'N' ? KNIGHT : c == 'B' ? BISHOP : c == 'R' ? ROOK : c == 'Q' ? QUEEN : c == 'K' ? KING : -1;
    if (col < 0 || t < 0) { PyErr_Format(PyExc_ValueError, "invalid piece %R", o); return -1; }
    return col | t;
}

static bool board_from_seq(PyObject* seq, uint8_t* out) {
    PyObject* fast = PySequence_Fast(seq, "board must be a sequence of 36 strings");
    if (!fast) return false;
    if (PySequence_Fast_GET_SIZE(fast) != 36) {
        PyErr_SetString(PyExc_ValueError, "board must contain exactly 36 squares");
        Py_DECREF(fast);
        return false;
    }
    for (int i = 0; i < 36; ++i) {
        const int p = piece_from_str(PySequence_Fast_GET_ITEM(fast, i));
        if (p < 0) { Py_DECREF(fast); return false; }
        out[i] = (uint8_t)p;
    }
    Py_DECREF(fast);
    return true;
}

// ---- xoshiro256** (used for the move shuffle that the original did with random.shuffle)
static uint64_t g_rng[4] = {1, 2, 3, 4};
static inline uint64_t rotl64(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
static inline uint64_t rng_next() {
    uint64_t* s = g_rng;
    const uint64_t r = rotl64(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = rotl64(s[3], 45);
    return r;
}
static void rng_seed(uint64_t x) {
    for (int i = 0; i < 4; ++i) {
        x += 0x9E3779B97F4A7C15ULL;
        uint64_t z = x;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        g_rng[i] = z ^ (z >> 31);
    }
}

// Move (base type; ChessEngine.py subclasses it to add __str__ & friends)
typedef struct { PyObject_HEAD uint32_t code; } MoveObj;

static PyTypeObject* g_MoveBase = nullptr;   // _MoveBase
static PyTypeObject* g_MoveCls = nullptr;    // registered python subclass (or the base before registration)
static PyObject* g_move_cache[1 << 20];      // code -> shared Move object (strong refs, never freed)

static inline uint32_t MC(PyObject* o) { return ((MoveObj*)o)->code; }

static PyObject* move_from_code(uint32_t code) {
    code &= 0xFFFFF;
    PyObject* o = g_move_cache[code];
    if (o) { Py_INCREF(o); return o; }
    PyTypeObject* t = g_MoveCls ? g_MoveCls : g_MoveBase;
    o = t->tp_alloc(t, 0);
    if (!o) return nullptr;
    ((MoveObj*)o)->code = code;
    g_move_cache[code] = o;
    Py_INCREF(o);
    return o;
}

static PyObject* move_new(PyTypeObject* type, PyObject* args, PyObject* kwds) {
    static const char* kwlist[] = {"startSq", "endSq", "board", nullptr};
    PyObject *s, *e, *board;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "OOO", (char**)kwlist, &s, &e, &board)) return nullptr;
    long sr, sc, er, ec;
    if (!PySequence_Check(s) || !PySequence_Check(e) || PySequence_Size(s) != 2 || PySequence_Size(e) != 2) {
        PyErr_SetString(PyExc_TypeError, "startSq and endSq must be (row, col) pairs");
        return nullptr;
    }
    PyObject *a = PySequence_GetItem(s, 0), *b = PySequence_GetItem(s, 1), *c = PySequence_GetItem(e, 0), *d = PySequence_GetItem(e, 1);
    if (!a || !b || !c || !d) { Py_XDECREF(a); Py_XDECREF(b); Py_XDECREF(c); Py_XDECREF(d); return nullptr; }
    sr = PyLong_AsLong(a); sc = PyLong_AsLong(b); er = PyLong_AsLong(c); ec = PyLong_AsLong(d);
    Py_DECREF(a); Py_DECREF(b); Py_DECREF(c); Py_DECREF(d);
    if (PyErr_Occurred()) return nullptr;
    if (sr < 0 || sr > 5 || sc < 0 || sc > 5 || er < 0 || er > 5 || ec < 0 || ec > 5) {
        PyErr_SetString(PyExc_IndexError, "square out of range (rows and columns must be 0..5)");
        return nullptr;
    }
    const int from = (int)(sr * 6 + sc), to = (int)(er * 6 + ec);
    PyObject* p1 = PySequence_GetItem(board, from);
    PyObject* p2 = p1 ? PySequence_GetItem(board, to) : nullptr;
    if (!p1 || !p2) { Py_XDECREF(p1); Py_XDECREF(p2); return nullptr; }
    const int moved = piece_from_str(p1), cap = piece_from_str(p2);
    Py_DECREF(p1); Py_DECREF(p2);
    if (moved < 0 || cap < 0) return nullptr;
    // const uint32_t code = enc(from, to, moved, cap);
    const bool isCastle = (moved & 7) == KING && (((to % 6) - (from % 6)) == 2 || ((to % 6) - (from % 6)) == -2);
    const uint32_t code = enc(from, to, moved, isCastle ? 0 : cap);
    if (type == g_MoveCls || type == g_MoveBase) return move_from_code(code);
    PyObject* o = type->tp_alloc(type, 0);
    if (o) ((MoveObj*)o)->code = code;
    return o;
}

static void move_dealloc(PyObject* self) {
    PyTypeObject* tp = Py_TYPE(self);
    tp->tp_free(self);
    Py_DECREF(tp);
}

static PyObject* move_richcompare(PyObject* a, PyObject* b, int op) {
    if (op != Py_EQ && op != Py_NE) Py_RETURN_NOTIMPLEMENTED;
    if (!PyObject_TypeCheck(b, g_MoveBase)) {
        if (b == Py_None) { if (op == Py_EQ) Py_RETURN_FALSE; Py_RETURN_TRUE; }
        Py_RETURN_NOTIMPLEMENTED;
    }
    const bool eq = (MC(a) & 0xFFF) == (MC(b) & 0xFFF);   // same moveID == same start & end square
    if (op == Py_EQ) return PyBool_FromLong(eq);
    return PyBool_FromLong(!eq);
}
static Py_hash_t move_hash(PyObject* self) { return (Py_hash_t)(MC(self) & 0xFFF); }

#define MV_GET(name, expr)                                                       \
    static PyObject* mv_##name(PyObject* o, void*) { const uint32_t c = MC(o); (void)c; return expr; }
MV_GET(startRow, PyLong_FromLong((c & 63) / 6))
MV_GET(startCol, PyLong_FromLong((c & 63) % 6))
MV_GET(startRC, PyLong_FromLong(c & 63))
MV_GET(endRow, PyLong_FromLong(((c >> 6) & 63) / 6))
MV_GET(endCol, PyLong_FromLong(((c >> 6) & 63) % 6))
MV_GET(endRC, PyLong_FromLong((c >> 6) & 63))
MV_GET(pieceMoved, (Py_INCREF(g_pstr[(c >> 12) & 15]), g_pstr[(c >> 12) & 15]))
MV_GET(pieceCaptured, (Py_INCREF(g_pstr[(c >> 16) & 15]), g_pstr[(c >> 16) & 15]))
MV_GET(moveID, PyLong_FromLong((long)(((c & 63) / 6) * 1000 + ((c & 63) % 6) * 100 + (((c >> 6) & 63) / 6) * 10 + (((c >> 6) & 63) % 6))))
MV_GET(isPawnPromotion, PyBool_FromLong((((c >> 12) & 15) == WP && ((c >> 6) & 63) < 6) || (((c >> 12) & 15) == BP && ((c >> 6) & 63) >= 30)))
MV_GET(isCastleMove, PyBool_FromLong(((((c >> 12) & 15) & 7) == KING) && ((((c >> 6) & 63) % 6) - ((c & 63) % 6) == 2 || (((c >> 6) & 63) % 6) - ((c & 63) % 6) == -2)))
MV_GET(isCapture, PyBool_FromLong(((c >> 16) & 15) != 0))
MV_GET(created_timestamp, PyUnicode_FromString(""))
MV_GET(code, PyLong_FromUnsignedLong(c))

static PyGetSetDef move_getset[] = {
    {"startRow", mv_startRow, nullptr, nullptr, nullptr}, {"startCol", mv_startCol, nullptr, nullptr, nullptr},
    {"startRC", mv_startRC, nullptr, nullptr, nullptr},   {"endRow", mv_endRow, nullptr, nullptr, nullptr},
    {"endCol", mv_endCol, nullptr, nullptr, nullptr},     {"endRC", mv_endRC, nullptr, nullptr, nullptr},
    {"pieceMoved", mv_pieceMoved, nullptr, nullptr, nullptr}, {"pieceCaptured", mv_pieceCaptured, nullptr, nullptr, nullptr},
    {"moveID", mv_moveID, nullptr, nullptr, nullptr},     {"isPawnPromotion", mv_isPawnPromotion, nullptr, nullptr, nullptr},
    {"isCastleMove", mv_isCastleMove, nullptr, nullptr, nullptr}, {"isCapture", mv_isCapture, nullptr, nullptr, nullptr},
    {"created_timestamp", mv_created_timestamp, nullptr, nullptr, nullptr}, {"code", mv_code, nullptr, nullptr, nullptr},
    {nullptr, nullptr, nullptr, nullptr, nullptr}};

static PyObject* move_from_code_cls(PyObject*, PyObject* arg) {
    const unsigned long c = PyLong_AsUnsignedLong(arg);
    if (PyErr_Occurred()) return nullptr;
    return move_from_code((uint32_t)c);
}
static PyObject* move_reduce(PyObject* self, PyObject*) {
    PyObject* fn = PyObject_GetAttrString((PyObject*)Py_TYPE(self), "_from_code");
    if (!fn) return nullptr;
    PyObject* r = Py_BuildValue("(O(k))", fn, (unsigned long)MC(self));
    Py_DECREF(fn);
    return r;
}
static PyMethodDef move_methods[] = {
    {"_from_code", move_from_code_cls, METH_O | METH_CLASS, "Return the shared Move object for a packed move code."},
    {"__reduce__", move_reduce, METH_NOARGS, nullptr},
    {nullptr, nullptr, 0, nullptr}};

static PyType_Slot move_slots[] = {
    {Py_tp_new, (void*)move_new},           {Py_tp_dealloc, (void*)move_dealloc},
    {Py_tp_richcompare, (void*)move_richcompare}, {Py_tp_hash, (void*)move_hash},
    {Py_tp_getset, (void*)move_getset},     {Py_tp_methods, (void*)move_methods},
    {Py_tp_doc, (void*)"Base class of ChessEngine.Move (immutable, shared, packed in 20 bits)."},
    {0, nullptr}};
static PyType_Spec move_spec = {"_chessfast._MoveBase", (int)sizeof(MoveObj), 0,
                                Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE, move_slots};


// GameState (base type; ChessEngine.py subclasses it to add class constants)
typedef struct {
    PyObject_HEAD
    Game* g;
    PyObject* boardCache;   // live list of 36 strings, or nullptr until first requested
    Info last;              // pins/checks of the last getValidMoves()
    int lastKs;
} GSObj;

static PyTypeObject* g_GSBase = nullptr;

// static const uint8_t DIANA[36] = {BR, BB, BN, BK, BB, BR,
//                                   BP, BP, BP, BP, BP, BP,
//                                   0, 0, 0, 0, 0, 0,
//                                   0, 0, 0, 0, 0, 0,
//                                   WP, WP, WP, WP, WP, WP,
//                                   WR, WB, WN, WK, WB, WR};

static const uint8_t DIANA[36] = {BR, BN, BQ, BK, BN, BR,
                                  BP, BP, BP, BP, BP, BP,
                                  0, 0, 0, 0, 0, 0,
                                  0, 0, 0, 0, 0, 0,
                                  WP, WP, WP, WP, WP, WP,
                                  WR, WN, WQ, WK, WN, WR};



static PyObject* gs_new(PyTypeObject* type, PyObject*, PyObject*) {
    GSObj* self = (GSObj*)type->tp_alloc(type, 0);
    if (!self) return nullptr;
    self->g = new (std::nothrow) Game();
    if (!self->g) { Py_DECREF(self); return PyErr_NoMemory(); }
    self->boardCache = nullptr;
    self->lastKs = -1;
    self->g->load(DIANA, 0);
    return (PyObject*)self;
}
static void gs_dealloc(PyObject* o) {
    GSObj* self = (GSObj*)o;
    PyTypeObject* tp = Py_TYPE(o);
    Py_CLEAR(self->boardCache);
    delete self->g;
    tp->tp_free(o);
    Py_DECREF(tp);
}
static int gs_init(PyObject* o, PyObject* args, PyObject* kwds) {
    GSObj* self = (GSObj*)o;
    static const char* kwlist[] = {"board", "whiteToMove", nullptr};
    PyObject* board = nullptr;
    int wtm = 1;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "|Op", (char**)kwlist, &board, &wtm)) return -1;
    if (board && board != Py_None) {
        uint8_t bd[36];
        if (!board_from_seq(board, bd)) return -1;
        if (!self->g->load(bd, wtm ? 0 : 1)) {
            PyErr_SetString(PyExc_ValueError, "Both kings have to be present on the board!");
            return -1;
        }
        Py_CLEAR(self->boardCache);
    } else if (!wtm) {
        self->g->b.stm = 1;
    }
    return 0;
}

// ---- keep the live `board` list in sync after a change of the core board
static void sync_board(GSObj* self) {
    PyObject* L = self->boardCache;
    if (!L) return;
    const Board& b = self->g->b;
    if (b.ntouched > 12) {
        for (int i = 0; i < 36; ++i) {
            PyObject* ns = g_pstr[b.sq[i]];
            Py_INCREF(ns);
            PyObject* old = PyList_GET_ITEM(L, i);
            PyList_SET_ITEM(L, i, ns);
            Py_DECREF(old);
        }
        return;
    }
    for (int k = 0; k < b.ntouched; ++k) {
        const int i = b.touched[k];
        PyObject* ns = g_pstr[b.sq[i]];
        PyObject* old = PyList_GET_ITEM(L, i);
        if (old != ns) {
            Py_INCREF(ns);
            PyList_SET_ITEM(L, i, ns);
            Py_DECREF(old);
        }
    }
}

static PyObject* gs_get_board(PyObject* o, void*) {
    GSObj* self = (GSObj*)o;
    if (!self->boardCache) {
        PyObject* L = PyList_New(36);
        if (!L) return nullptr;
        for (int i = 0; i < 36; ++i) { PyObject* s = g_pstr[self->g->b.sq[i]]; Py_INCREF(s); PyList_SET_ITEM(L, i, s); }
        self->boardCache = L;
    }
    Py_INCREF(self->boardCache);
    return self->boardCache;
}
static int gs_set_board(PyObject* o, PyObject* v, void*) {
    GSObj* self = (GSObj*)o;
    if (!v) { PyErr_SetString(PyExc_AttributeError, "cannot delete board"); return -1; }
    uint8_t bd[36];
    if (!board_from_seq(v, bd)) return -1;
    self->g->b.reloadMailbox(bd);
    self->g->b.ntouched = 255;
    // keep the live list object if it exists (aliases stay valid), else nothing to do
    sync_board(self);
    return 0;
}

// ---- moves
static PyObject* moves_to_list(const uint32_t* mv, int n) {
    PyObject* L = PyList_New(n);
    if (!L) return nullptr;
    for (int i = 0; i < n; ++i) {
        PyObject* m = move_from_code(mv[i]);
        if (!m) { Py_DECREF(L); return nullptr; }
        PyList_SET_ITEM(L, i, m);
    }
    return L;
}

static PyObject* gs_getValidMoves(PyObject* o, PyObject*) {
    GSObj* self = (GSObj*)o;
    Game* g = self->g;
    uint32_t mv[MAXMOVES];
    Info info;
    const int n = genLegal(g->b, mv, &info);
    self->last = info;
    self->lastKs = g->b.ksq[g->b.stm];
    g->inCheck = info.checkers != 0;
    if (g->inCheck && n == 0) g->checkMate = true;
    if (n == 0 && !g->checkMate) g->staleMate = true;
    for (int i = n - 1; i > 0; --i) {                        // Fisher-Yates shuffle, like random.shuffle()
        const int j = (int)(((rng_next() >> 32) * (uint64_t)(i + 1)) >> 32);
        const uint32_t t = mv[i]; mv[i] = mv[j]; mv[j] = t;
    }
    return moves_to_list(mv, n);
}

static PyObject* gs_getAllPossibleMoves(PyObject* o, PyObject*) {
    GSObj* self = (GSObj*)o;
    uint32_t mv[MAXMOVES];
    const int n = genPseudo(self->g->b, mv);
    return moves_to_list(mv, n);
}

static PyObject* gs_makeMove(PyObject* o, PyObject* m) {
    GSObj* self = (GSObj*)o;
    if (!PyObject_TypeCheck(m, g_MoveBase)) { PyErr_SetString(PyExc_TypeError, "makeMove() expects a Move"); return nullptr; }
    self->g->make(MC(m));
    if (self->boardCache) sync_board(self);
    Py_RETURN_NONE;
}
static PyObject* gs_undoMove(PyObject* o, PyObject*) {
    GSObj* self = (GSObj*)o;
    if (self->g->unmake() && self->boardCache) sync_board(self);
    Py_RETURN_NONE;
}

static PyObject* gs_squareUnderAttack(PyObject* o, PyObject* args) {
    GSObj* self = (GSObj*)o;
    int r, c;
    if (!PyArg_ParseTuple(args, "ii", &r, &c)) return nullptr;
    if (r < 0 || r > 5 || c < 0 || c > 5) { PyErr_SetString(PyExc_IndexError, "square out of range"); return nullptr; }
    return PyBool_FromLong(quirkAttacked(self->g->b, self->g->b.stm, r * 6 + c));
}

// pins / checks as the original reports them: (row, col, dRow, dCol)
static void build_pins_checks(const Board& b, const Info& info, int ks, PyObject** pins, PyObject** checks) {
    *pins = PyList_New(0);
    *checks = PyList_New(0);
    if (!*pins || !*checks || ks < 0) return;
    const int kr = ks / 6, kc = ks % 6;
    auto sgn = [](int v) { return (v > 0) - (v < 0); };
    U64 x = info.pinned;
    while (x) {
        const int s = pop_lsb(x);
        PyObject* t = Py_BuildValue("(iiii)", s / 6, s % 6, sgn(s / 6 - kr), sgn(s % 6 - kc));
        if (t) { PyList_Append(*pins, t); Py_DECREF(t); }
    }
    x = info.checkers;
    while (x) {
        const int s = pop_lsb(x);
        const bool knight = (b.sq[s] & 7) == KNIGHT;
        const int dr = knight ? s / 6 - kr : sgn(s / 6 - kr), dc = knight ? s % 6 - kc : sgn(s % 6 - kc);
        PyObject* t = Py_BuildValue("(iiii)", s / 6, s % 6, dr, dc);
        if (t) { PyList_Append(*checks, t); Py_DECREF(t); }
    }
}
static PyObject* gs_checkForPinsAndChecks(PyObject* o, PyObject*) {
    GSObj* self = (GSObj*)o;
    Info info;
    genImpl<true, false>(self->g->b, nullptr, &info);
    PyObject *pins, *checks;
    build_pins_checks(self->g->b, info, self->g->b.ksq[self->g->b.stm], &pins, &checks);
    if (!pins || !checks) { Py_XDECREF(pins); Py_XDECREF(checks); return nullptr; }
    PyObject* r = Py_BuildValue("(ONN)", info.checkers ? Py_True : Py_False, pins, checks);
    return r;
}
static PyObject* gs_get_pins(PyObject* o, void*) {
    GSObj* self = (GSObj*)o;
    PyObject *pins, *checks;
    build_pins_checks(self->g->b, self->last, self->lastKs, &pins, &checks);
    Py_XDECREF(checks);
    return pins;
}
static PyObject* gs_get_checks(PyObject* o, void*) {
    GSObj* self = (GSObj*)o;
    PyObject *pins, *checks;
    build_pins_checks(self->g->b, self->last, self->lastKs, &pins, &checks);
    Py_XDECREF(pins);
    return checks;
}

// ---- perft / divide (release the GIL: these can run for a long time)
static PyObject* gs_perft(PyObject* o, PyObject* args, PyObject* kwds) {
    GSObj* self = (GSObj*)o;
    static const char* kwlist[] = {"depth", "threads", "hashed", nullptr};
    int depth, threads = 1, hashed = 0;
    if (!PyArg_ParseTupleAndKeywords(args, kwds, "i|ip", (char**)kwlist, &depth, &threads, &hashed)) return nullptr;
    const Board b = self->g->b;
    uint64_t n = 0;
    Py_BEGIN_ALLOW_THREADS
    if (hashed) { PerftTT tt(22); Board c = b; n = tt.run(c, depth); }
    else if (threads > 1) n = perftParallel(b, depth, threads);
    else n = perft(b, depth);
    Py_END_ALLOW_THREADS
    return PyLong_FromUnsignedLongLong(n);
}
static PyObject* gs_divide(PyObject* o, PyObject* args) {
    GSObj* self = (GSObj*)o;
    int depth;
    if (!PyArg_ParseTuple(args, "i", &depth)) return nullptr;
    uint32_t mv[MAXMOVES];
    const int n = genLegal(self->g->b, mv);
    PyObject* L = PyList_New(n);
    if (!L) return nullptr;
    for (int i = 0; i < n; ++i) {
        Board c = self->g->b;
        makeBoard<false>(c, mv[i]);
        const uint64_t cnt = depth <= 1 ? 1 : perft(c, depth - 1);
        PyObject* m = move_from_code(mv[i]);
        PyObject* t = m ? Py_BuildValue("(NK)", m, (unsigned long long)cnt) : nullptr;
        if (!t) { Py_XDECREF(m); Py_DECREF(L); return nullptr; }
        PyList_SET_ITEM(L, i, t);
    }
    return L;
}

// ---- plain properties
static PyObject* gs_get_wtm(PyObject* o, void*) { return PyBool_FromLong(((GSObj*)o)->g->b.stm == 0); }
static int gs_set_wtm(PyObject* o, PyObject* v, void*) {
    if (!v) { PyErr_SetString(PyExc_AttributeError, "cannot delete whiteToMove"); return -1; }
    const int t = PyObject_IsTrue(v);
    if (t < 0) return -1;
    ((GSObj*)o)->g->b.stm = t ? 0 : 1;
    return 0;
}
static PyObject* gs_get_moveLog(PyObject* o, void*) {
    const Game* g = ((GSObj*)o)->g;
    const Py_ssize_t n = (Py_ssize_t)g->hist.size();
    PyObject* L = PyList_New(n);
    if (!L) return nullptr;
    for (Py_ssize_t i = 0; i < n; ++i) {
        PyObject* m = move_from_code(g->hist[(size_t)i].mv);
        if (!m) { Py_DECREF(L); return nullptr; }
        PyList_SET_ITEM(L, i, m);
    }
    return L;
}
static PyObject* gs_get_wk(PyObject* o, void*) { const int k = ((GSObj*)o)->g->b.ksq[0]; return Py_BuildValue("(ii)", k / 6, k % 6); }
static PyObject* gs_get_bk(PyObject* o, void*) { const int k = ((GSObj*)o)->g->b.ksq[1]; return Py_BuildValue("(ii)", k / 6, k % 6); }

static PyObject* make_rights(int r) {
    if (!g_castle_cls) { PyErr_SetString(PyExc_RuntimeError, "CastleRights class not registered"); return nullptr; }
    return PyObject_CallFunction(g_castle_cls, "OOOO", (r & RT_WKS) ? Py_True : Py_False, (r & RT_BKS) ? Py_True : Py_False,
                                 (r & RT_WQS) ? Py_True : Py_False, (r & RT_BQS) ? Py_True : Py_False);
}
static PyObject* gs_get_rights(PyObject* o, void*) { return make_rights(((GSObj*)o)->g->b.rights); }
static int gs_set_rights(PyObject* o, PyObject* v, void*) {
    if (!v) { PyErr_SetString(PyExc_AttributeError, "cannot delete currentCastlingRight"); return -1; }
    int r = 0;
    static const char* names[4] = {"wks", "bks", "wqs", "bqs"};
    static const int bits[4] = {RT_WKS, RT_BKS, RT_WQS, RT_BQS};
    for (int i = 0; i < 4; ++i) {
        PyObject* a = PyObject_GetAttrString(v, names[i]);
        if (!a) return -1;
        const int t = PyObject_IsTrue(a);
        Py_DECREF(a);
        if (t < 0) return -1;
        if (t) r |= bits[i];
    }
    ((GSObj*)o)->g->b.rights = (uint8_t)r;
    return 0;
}
static PyObject* gs_get_rightsLog(PyObject* o, void*) {
    const Game* g = ((GSObj*)o)->g;
    PyObject* L = PyList_New(0);
    if (!L) return nullptr;
    PyObject* r0 = make_rights(g->rights0);
    if (!r0 || PyList_Append(L, r0) < 0) { Py_XDECREF(r0); Py_DECREF(L); return nullptr; }
    Py_DECREF(r0);
    for (const Undo& u : g->hist) {
        PyObject* r = make_rights(u.rights);
        if (!r || PyList_Append(L, r) < 0) { Py_XDECREF(r); Py_DECREF(L); return nullptr; }
        Py_DECREF(r);
    }
    return L;
}

#define GS_FLAG(name, field)                                                                         \
    static PyObject* gs_get_##name(PyObject* o, void*) { return PyBool_FromLong(((GSObj*)o)->g->field); } \
    static int gs_set_##name(PyObject* o, PyObject* v, void*) {                                      \
        if (!v) { PyErr_SetString(PyExc_AttributeError, "cannot delete " #name); return -1; }         \
        const int t = PyObject_IsTrue(v);                                                            \
        if (t < 0) return -1;                                                                        \
        ((GSObj*)o)->g->field = t != 0;                                                              \
        return 0;                                                                                    \
    }
GS_FLAG(checkMate, checkMate)
GS_FLAG(staleMate, staleMate)
GS_FLAG(draw, draw)
GS_FLAG(threefold, threefold)
GS_FLAG(illegal_move_done, illegal)
GS_FLAG(inCheck, inCheck)

static PyObject* gs_str(PyObject* o) {
    const Board& b = ((GSObj*)o)->g->b;
    std::string s;
    for (int i = 0; i < 36; ++i) { s += PNAMES[b.sq[i]]; s += (i % 6 == 5) ? '\n' : ' '; }
    return PyUnicode_FromStringAndSize(s.data(), (Py_ssize_t)s.size());
}

// ---- (de)serialisation for pickle / copy
static std::string serialize(const Game& g) {
    std::string s;
    s.reserve(64 + g.hist.size() * 16);
    auto put = [&](const void* p, size_t n) { s.append((const char*)p, n); };
    const uint32_t magic = 0x44434631u;
    put(&magic, 4);
    put(g.b.sq, 36);
    const uint8_t misc[5] = {g.b.stm, g.b.rights, g.rights0, g.b.ksq[0], g.b.ksq[1]};
    put(misc, 5);
    const uint8_t fl[6] = {(uint8_t)g.checkMate, (uint8_t)g.staleMate, (uint8_t)g.draw, (uint8_t)g.threefold, (uint8_t)g.illegal, (uint8_t)g.inCheck};
    put(fl, 6);
    const uint32_t n = (uint32_t)g.hist.size();
    put(&n, 4);
    for (const Undo& u : g.hist) { put(&u.mv, 4); put(&u.hash, 8); put(&u.base, 2); put(&u.rights, 1); }
    return s;
}
static bool deserialize(Game& g, const char* p, size_t len) {
    size_t pos = 0;
    auto get = [&](void* d, size_t n) { if (pos + n > len) return false; std::memcpy(d, p + pos, n); pos += n; return true; };
    uint32_t magic = 0;
    uint8_t sq[36], misc[5], fl[6];
    uint32_t n = 0;
    if (!get(&magic, 4) || magic != 0x44434631u || !get(sq, 36) || !get(misc, 5) || !get(fl, 6) || !get(&n, 4)) return false;
    if (!g.load(sq, misc[0])) return false;
    g.b.rights = misc[1]; g.rights0 = misc[2]; g.b.ksq[0] = misc[3]; g.b.ksq[1] = misc[4];
    g.checkMate = fl[0]; g.staleMate = fl[1]; g.draw = fl[2]; g.threefold = fl[3]; g.illegal = fl[4]; g.inCheck = fl[5];
    g.hist.clear();
    g.hist.reserve(n + 64);
    for (uint32_t i = 0; i < n; ++i) {
        Undo u;
        if (!get(&u.mv, 4) || !get(&u.hash, 8) || !get(&u.base, 2) || !get(&u.rights, 1)) return false;
        g.hist.push_back(u);
    }
    return true;
}

static PyObject* gs_clone(PyObject* o) {
    GSObj* self = (GSObj*)o;
    PyTypeObject* t = Py_TYPE(o);
    GSObj* c = (GSObj*)t->tp_alloc(t, 0);
    if (!c) return nullptr;
    c->g = new (std::nothrow) Game(*self->g);
    if (!c->g) { Py_DECREF(c); return PyErr_NoMemory(); }
    c->boardCache = nullptr;
    c->last = self->last;
    c->lastKs = self->lastKs;
    // copy instance __dict__ (user attributes set on subclass instances)
    PyObject* d = PyObject_GenericGetDict(o, nullptr);
    if (d) {
        if (PyDict_Size(d) > 0) {
            PyObject* d2 = PyDict_Copy(d);
            if (d2) { PyObject_GenericSetDict((PyObject*)c, d2, nullptr); Py_DECREF(d2); }
        }
        Py_DECREF(d);
    } else PyErr_Clear();
    return (PyObject*)c;
}
static PyObject* gs_copy(PyObject* o, PyObject*) { return gs_clone(o); }
static PyObject* gs_deepcopy(PyObject* o, PyObject*) { return gs_clone(o); }

static PyObject* gs_rebuild(PyObject*, PyObject* args) {
    PyObject* cls;
    const char* buf;
    Py_ssize_t len;
    if (!PyArg_ParseTuple(args, "Oy#", &cls, &buf, &len)) return nullptr;
    PyObject* empty = PyTuple_New(0);
    if (!empty) return nullptr;
    PyObject* o = ((PyTypeObject*)cls)->tp_new((PyTypeObject*)cls, empty, nullptr);
    Py_DECREF(empty);
    if (!o) return nullptr;
    if (!deserialize(*((GSObj*)o)->g, buf, (size_t)len)) {
        Py_DECREF(o);
        PyErr_SetString(PyExc_ValueError, "corrupt GameState pickle");
        return nullptr;
    }
    return o;
}
static PyObject* g_rebuild_fn = nullptr;
static PyObject* gs_reduce(PyObject* o, PyObject*) {
    GSObj* self = (GSObj*)o;
    const std::string blob = serialize(*self->g);
    PyObject* state = nullptr;
    PyObject* d = PyObject_GenericGetDict(o, nullptr);
    if (d) { if (PyDict_Size(d) > 0) state = d; else Py_DECREF(d); } else PyErr_Clear();
    PyObject* r;
    if (state) r = Py_BuildValue("(O(Oy#)N)", g_rebuild_fn, (PyObject*)Py_TYPE(o), blob.data(), (Py_ssize_t)blob.size(), state);
    else r = Py_BuildValue("(O(Oy#))", g_rebuild_fn, (PyObject*)Py_TYPE(o), blob.data(), (Py_ssize_t)blob.size());
    return r;
}

static PyMethodDef gs_methods[] = {
    {"getValidMoves", gs_getValidMoves, METH_NOARGS, "All legal moves (shuffled), updates checkMate/staleMate/inCheck."},
    {"getAllPossibleMoves", gs_getAllPossibleMoves, METH_NOARGS, "Moves ignoring checks (pins respected, no castling)."},
    {"makeMove", gs_makeMove, METH_O, "Play a move."},
    {"undoMove", gs_undoMove, METH_NOARGS, "Take back the last move."},
    {"squareUnderAttack", gs_squareUnderAttack, METH_VARARGS, "Original engine's squareUnderAttack(r, c)."},
    {"checkForPinsAndChecks", gs_checkForPinsAndChecks, METH_NOARGS, "(inCheck, pins, checks) for the side to move."},
    {"perft", (PyCFunction)(void (*)(void))gs_perft, METH_VARARGS | METH_KEYWORDS, "perft(depth, threads=1, hashed=False) -> number of leaf nodes."},
    {"divide", gs_divide, METH_VARARGS, "divide(depth) -> [(move, nodes)]"},
    {"__copy__", gs_copy, METH_NOARGS, nullptr},
    {"__deepcopy__", gs_deepcopy, METH_O, nullptr},
    {"__reduce__", gs_reduce, METH_NOARGS, nullptr},
    {nullptr, nullptr, 0, nullptr}};

#define GSET(name) {#name, gs_get_##name, gs_set_##name, nullptr, nullptr}
static PyGetSetDef gs_getset[] = {
    {"board", gs_get_board, gs_set_board, "live list of 36 piece strings", nullptr},
    {"whiteToMove", gs_get_wtm, gs_set_wtm, nullptr, nullptr},
    {"moveLog", gs_get_moveLog, nullptr, "list of the moves played so far", nullptr},
    {"whiteKingLocation", gs_get_wk, nullptr, nullptr, nullptr},
    {"blackKingLocation", gs_get_bk, nullptr, nullptr, nullptr},
    {"currentCastlingRight", gs_get_rights, gs_set_rights, nullptr, nullptr},
    {"castleRightsLog", gs_get_rightsLog, nullptr, nullptr, nullptr},
    {"pins", gs_get_pins, nullptr, nullptr, nullptr},
    {"checks", gs_get_checks, nullptr, nullptr, nullptr},
    GSET(checkMate), GSET(staleMate), GSET(draw), GSET(threefold), GSET(illegal_move_done), GSET(inCheck),
    {nullptr, nullptr, nullptr, nullptr, nullptr}};

static PyType_Slot gs_slots[] = {
    {Py_tp_new, (void*)gs_new}, {Py_tp_init, (void*)gs_init}, {Py_tp_dealloc, (void*)gs_dealloc},
    {Py_tp_methods, (void*)gs_methods}, {Py_tp_getset, (void*)gs_getset}, {Py_tp_str, (void*)gs_str},
    {Py_tp_doc, (void*)"Native game state (drop-in for ChessEngine.GameState)."},
    {0, nullptr}};
static PyType_Spec gs_spec = {"_chessfast._GameStateBase", (int)sizeof(GSObj), 0,
                              Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE, gs_slots};

// module
static PyObject* mod_register(PyObject*, PyObject* args) {
    PyObject *mc, *cr;
    if (!PyArg_ParseTuple(args, "OO", &mc, &cr)) return nullptr;
    if (!PyType_Check(mc) || !PyType_IsSubtype((PyTypeObject*)mc, g_MoveBase)) {
        PyErr_SetString(PyExc_TypeError, "first argument must be a subclass of _MoveBase");
        return nullptr;
    }
    for (auto& e : g_move_cache) { Py_CLEAR(e); }      // drop objects created before registration
    g_MoveCls = (PyTypeObject*)mc;
    Py_INCREF(mc);
    Py_XSETREF(g_castle_cls, cr);
    Py_INCREF(cr);
    Py_RETURN_NONE;
}
static PyObject* mod_seed(PyObject*, PyObject* arg) {
    const unsigned long long s = PyLong_AsUnsignedLongLongMask(arg);
    if (PyErr_Occurred()) return nullptr;
    rng_seed(s);
    Py_RETURN_NONE;
}
static PyMethodDef mod_methods[] = {
    {"_register", mod_register, METH_VARARGS, "register the python Move subclass and CastleRights class"},
    {"seed", mod_seed, METH_O, "seed the move-shuffling RNG (default: seeded from random.getrandbits at import)"},
    {"_rebuild", gs_rebuild, METH_VARARGS, "pickle helper"},
    {nullptr, nullptr, 0, nullptr}};

static struct PyModuleDef moddef = {PyModuleDef_HEAD_INIT, "_chessfast", "Native engine for ChessEngine.py", -1, mod_methods,
                                    nullptr, nullptr, nullptr, nullptr};

PyMODINIT_FUNC PyInit__chessfast(void) {
    for (int i = 0; i < 16; ++i) {
        if (!PNAMES[i]) { g_pstr[i] = PyUnicode_InternFromString("??"); continue; }
        g_pstr[i] = PyUnicode_InternFromString(PNAMES[i]);
        if (!g_pstr[i]) return nullptr;
    }
    PyObject* m = PyModule_Create(&moddef);
    if (!m) return nullptr;
    g_MoveBase = (PyTypeObject*)PyType_FromSpec(&move_spec);
    g_GSBase = (PyTypeObject*)PyType_FromSpec(&gs_spec);
    if (!g_MoveBase || !g_GSBase) return nullptr;
    Py_INCREF(g_MoveBase);
    PyModule_AddObject(m, "_MoveBase", (PyObject*)g_MoveBase);
    Py_INCREF(g_GSBase);
    PyModule_AddObject(m, "_GameStateBase", (PyObject*)g_GSBase);
    g_rebuild_fn = PyObject_GetAttrString(m, "_rebuild");
    // seed the shuffle RNG from Python's `random` so random.seed(x) before importing/creating games is honoured
    uint64_t seed = 0x1234567;
    PyObject* rmod = PyImport_ImportModule("random");
    if (rmod) {
        PyObject* v = PyObject_CallMethod(rmod, "getrandbits", "i", 64);
        if (v) { seed = PyLong_AsUnsignedLongLongMask(v); Py_DECREF(v); }
        Py_DECREF(rmod);
    }
    PyErr_Clear();
    rng_seed(seed);
    PyModule_AddStringConstant(m, "__version__", "1.0");
    return m;
}
