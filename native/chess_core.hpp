#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#ifndef DC_NO_THREADS
#include <atomic>
#include <thread>
#endif

#ifdef _MSC_VER
#include <intrin.h>
#endif

namespace dc {

typedef uint64_t U64;

// ---------------------------------------------------------------- bit helpers
static inline int ctz64(U64 x) {
#ifdef _MSC_VER
    unsigned long i; _BitScanForward64(&i, x); return (int)i;
#else
    return __builtin_ctzll(x);
#endif
}
static inline int msb64(U64 x) {
#ifdef _MSC_VER
    unsigned long i; _BitScanReverse64(&i, x); return (int)i;
#else
    return 63 - __builtin_clzll(x);
#endif
}
static inline int popcnt64(U64 x) {
#if defined(_MSC_VER) && defined(_M_X64)
    return (int)__popcnt64(x);
#elif defined(_MSC_VER)
    int n = 0; while (x) { x &= x - 1; ++n; } return n;
#else
    return __builtin_popcountll(x);
#endif
}
static inline int pop_lsb(U64& x) { int s = ctz64(x); x &= x - 1; return s; }
static inline U64 bit(int s) { return 1ULL << s; }

// ------------------------------------------------------------------ constants
enum : int { EMPTY = 0, PAWN = 1, KNIGHT = 2, BISHOP = 3, ROOK = 4, QUEEN = 5, KING = 6 };
// piece code = type | (color << 3); white = 0, black = 1
enum : int { WP = 1, WN = 2, WB = 3, WR = 4, WQ = 5, WK = 6, BP = 9, BN = 10, BB = 11, BR = 12, BQ = 13, BK = 14 };
enum : int { RT_WKS = 1, RT_BKS = 2, RT_WQS = 4, RT_BQS = 8 };

static constexpr U64 FULL36 = (1ULL << 36) - 1;
static constexpr U64 colMask(int c) { U64 m = 0; for (int r = 0; r < 6; ++r) m |= 1ULL << (r * 6 + c); return m; }
static constexpr U64 NOT_A = FULL36 & ~colMask(0);   // squares with col != 0
static constexpr U64 NOT_F = FULL36 & ~colMask(5);   // squares with col != 5
static const int DR[8] = {-1, -1, 0, 1, 1, 1, 0, -1};   // N NE E SE S SW W NW
static const int DC[8] = {0, 1, 1, 1, 0, -1, -1, -1};

static inline uint32_t enc(int from, int to, int moved, int cap) {
    return (uint32_t)(from | (to << 6) | (moved << 12) | (cap << 16));
}

// ------------------------------------------------------------------- tables
struct Tables {
    U64 knight[36], king[36], pawnAtt[2][36];
    U64 ray[8][36];
    U64 rookEmpty[36], bishopEmpty[36];
    U64 between[36][36], line[36][36];
    U64 zob[36][16];
    // magic bitboards (portable multiply/shift, no PEXT needed)
    struct Magic { U64 mask, magic; const U64* tab; int shift; };
    Magic rm[36], bm[36];
    U64 pool[2 * 36 * 256];

    // slow reference attack along 4 directions, used only to build the magic tables
    U64 slowAtt(int s, U64 occ, const int* dirs) const {
        U64 a = 0;
        for (int k = 0; k < 4; ++k) {
            const int d = dirs[k];
            for (int i = 1; i < 6; ++i) {
                int rr = s / 6 + DR[d] * i, cc = s % 6 + DC[d] * i;
                if (rr < 0 || rr > 5 || cc < 0 || cc > 5) break;
                a |= bit(rr * 6 + cc);
                if (occ & bit(rr * 6 + cc)) break;
            }
        }
        return a;
    }
    void buildMagics() {
        static const int RD[4] = {0, 2, 4, 6}, BD[4] = {1, 3, 5, 7};
        U64 rs = 0x2545F4914F6CDD1DULL;
        auto rnd = [&]() { rs ^= rs >> 12; rs ^= rs << 25; rs ^= rs >> 27; return rs * 0x2545F4914F6CDD1DULL; };
        size_t off = 0;
        for (int type = 0; type < 2; ++type) {
            const int* dirs = type == 0 ? RD : BD;
            for (int s = 0; s < 36; ++s) {
                // relevant mask: ray squares except the last one in each direction (edge squares never block)
                U64 mask = 0;
                for (int k = 0; k < 4; ++k) {
                    const int d = dirs[k];
                    int r = s / 6, c = s % 6;
                    while (true) {
                        int nr = r + DR[d], nc = c + DC[d];
                        int nnr = nr + DR[d], nnc = nc + DC[d];
                        if (nr < 0 || nr > 5 || nc < 0 || nc > 5) break;
                        if (nnr < 0 || nnr > 5 || nnc < 0 || nnc > 5) break;   // nr,nc is an edge square -> skip it
                        mask |= bit(nr * 6 + nc);
                        r = nr; c = nc;
                    }
                }
                const int bits = popcnt64(mask), n = 1 << bits;
                U64 occs[256], refs[256];
                { U64 sub = 0; for (int i = 0; i < n; ++i) { occs[i] = sub; refs[i] = slowAtt(s, sub, dirs); sub = (sub - mask) & mask; } }
                U64* tab = &pool[off]; off += (size_t)n;
                U64 magic = 0;
                for (;;) {
                    magic = rnd() & rnd() & rnd();
                    if (popcnt64((mask * magic) >> 56) < 2) continue;
                    for (int i = 0; i < n; ++i) tab[i] = ~0ULL;
                    bool ok = true;
                    for (int i = 0; i < n && ok; ++i) {
                        const int idx = (int)((occs[i] * magic) >> (64 - bits));
                        if (tab[idx] == ~0ULL) tab[idx] = refs[i];
                        else if (tab[idx] != refs[i]) ok = false;
                    }
                    if (ok) break;
                }
                Magic& m = type == 0 ? rm[s] : bm[s];
                m.mask = mask; m.magic = magic; m.tab = tab; m.shift = 64 - bits;
            }
        }
    }

    Tables() {
        for (int s = 0; s < 36; ++s) {
            const int r = s / 6, c = s % 6;
            knight[s] = king[s] = pawnAtt[0][s] = pawnAtt[1][s] = 0;
            static const int KN[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
            for (auto& k : KN) { int rr = r + k[0], cc = c + k[1]; if (rr>=0&&rr<6&&cc>=0&&cc<6) knight[s] |= bit(rr*6+cc); }
            for (int d = 0; d < 8; ++d) { int rr = r + DR[d], cc = c + DC[d]; if (rr>=0&&rr<6&&cc>=0&&cc<6) king[s] |= bit(rr*6+cc); }
            for (int dc = -1; dc <= 1; dc += 2) {
                int cc = c + dc;
                if (cc < 0 || cc > 5) continue;
                if (r - 1 >= 0) pawnAtt[0][s] |= bit((r-1)*6+cc);   // white attacks "up"
                if (r + 1 <= 5) pawnAtt[1][s] |= bit((r+1)*6+cc);   // black attacks "down"
            }
            for (int d = 0; d < 8; ++d) {
                ray[d][s] = 0;
                for (int i = 1; i < 6; ++i) {
                    int rr = r + DR[d]*i, cc = c + DC[d]*i;
                    if (rr<0||rr>5||cc<0||cc>5) break;
                    ray[d][s] |= bit(rr*6+cc);
                }
            }
            rookEmpty[s]   = ray[0][s] | ray[2][s] | ray[4][s] | ray[6][s];
            bishopEmpty[s] = ray[1][s] | ray[3][s] | ray[5][s] | ray[7][s];
        }
        for (int a = 0; a < 36; ++a) for (int b = 0; b < 36; ++b) {
            between[a][b] = line[a][b] = 0;
            if (a == b) continue;
            int ra = a/6, ca = a%6, rb = b/6, cb = b%6;
            int dr = rb - ra, dc = cb - ca;
            bool aligned = (dr == 0 || dc == 0 || dr == dc || dr == -dc);
            if (!aligned) continue;
            int sr = (dr > 0) - (dr < 0), sc = (dc > 0) - (dc < 0);
            for (int r = ra + sr, c = ca + sc; !(r == rb && c == cb); r += sr, c += sc) between[a][b] |= bit(r*6+c);
            for (int r = ra, c = ca; r>=0&&r<6&&c>=0&&c<6; r += sr, c += sc) line[a][b] |= bit(r*6+c);
            for (int r = ra, c = ca; r>=0&&r<6&&c>=0&&c<6; r -= sr, c -= sc) line[a][b] |= bit(r*6+c);
        }
        buildMagics();
        U64 x = 0x9E3779B97F4A7C15ULL;
        for (int s = 0; s < 36; ++s) for (int p = 0; p < 16; ++p) {
            x += 0x9E3779B97F4A7C15ULL;
            U64 z = x;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            zob[s][p] = z ^ (z >> 31);
        }
    }
};
inline const Tables T;

static inline U64 rookAtt(int s, U64 occ) {
    const Tables::Magic& m = T.rm[s];
    return m.tab[((occ & m.mask) * m.magic) >> m.shift];
}
static inline U64 bishopAtt(int s, U64 occ) {
    const Tables::Magic& m = T.bm[s];
    return m.tab[((occ & m.mask) * m.magic) >> m.shift];
}

// -------------------------------------------------------------------- board
struct Board {
    uint8_t sq[36];     // mailbox, piece codes
    U64 pcs[16];        // bitboard per piece code
    U64 occ[2];         // per colour
    U64 hash;           // zobrist of the piece placement only
    uint8_t ksq[2];     // king squares (updated like the original: only when a king "moves")
    uint8_t stm;        // 0 = white to move
    uint8_t rights;     // RT_* bits
    uint8_t ntouched;   // squares changed since last reset (for syncing a Python list)
    uint8_t touched[12];

    template <bool TRACK = true>
    inline void setSq(int s, int p) {
        const int o = sq[s];
        if (o) { pcs[o] &= ~bit(s); occ[o >> 3] &= ~bit(s); if (TRACK) hash ^= T.zob[s][o]; }
        sq[s] = (uint8_t)p;
        if (p) { pcs[p] |= bit(s); occ[p >> 3] |= bit(s); if (TRACK) hash ^= T.zob[s][p]; }
        if (TRACK) {
            if (ntouched < 12) touched[ntouched] = (uint8_t)s;
            if (ntouched < 255) ++ntouched;
        }
    }
    // (re)load from 36 piece codes.  Castling rights as the original __init__ computes them.
    bool load(const uint8_t* bd, int side) {
        std::memset(this, 0, sizeof(*this));
        int wk = -1, bk = -1;
        for (int s = 0; s < 36; ++s) {
            if (bd[s] == WK && wk < 0) wk = s;
            if (bd[s] == BK && bk < 0) bk = s;
            setSq(s, bd[s]);
        }
        ntouched = 0;
        if (wk < 0 || bk < 0) return false;
        ksq[0] = (uint8_t)wk; ksq[1] = (uint8_t)bk; stm = (uint8_t)side;
        rights = (uint8_t)(((wk == 33 && bd[35] == WR) ? RT_WKS : 0) | ((bk == 3 && bd[5] == BR) ? RT_BKS : 0) |
                           ((wk == 33 && bd[30] == WR) ? RT_WQS : 0) | ((bk == 3 && bd[0] == BR) ? RT_BQS : 0));
        return true;
    }
    // recompute everything derived from the mailbox (after an external board edit)
    void reloadMailbox(const uint8_t* bd) {
        const uint8_t st = stm, rt = rights;
        uint8_t k[2] = {ksq[0], ksq[1]};
        std::memset(pcs, 0, sizeof(pcs)); occ[0] = occ[1] = 0; hash = 0;
        std::memset(sq, 0, sizeof(sq));
        for (int s = 0; s < 36; ++s) setSq(s, bd[s]);
        ntouched = 255;
        stm = st; rights = rt;
        int wk = -1, bk = -1;
        for (int s = 0; s < 36; ++s) { if (bd[s] == WK && wk < 0) wk = s; if (bd[s] == BK && bk < 0) bk = s; }
        ksq[0] = (uint8_t)(wk < 0 ? k[0] : wk); ksq[1] = (uint8_t)(bk < 0 ? k[1] : bk);
    }
};

static inline void updateRights(Board& b, int moved, int cap, int from, int to) {
    uint8_t r = b.rights;
    if (moved == WK) r &= ~(RT_WKS | RT_WQS);
    else if (moved == BK) r &= ~(RT_BKS | RT_BQS);
    else if (moved == WR) { if (from == 30) r &= ~RT_WQS; else if (from == 35) r &= ~RT_WKS; }
    else if (moved == BR) { if (from == 0) r &= ~RT_BQS; else if (from == 5) r &= ~RT_BKS; }
    if (cap == WR) { if (to == 30) r &= ~RT_WQS; else if (to == 35) r &= ~RT_WKS; }
    else if (cap == BR) { if (to == 0) r &= ~RT_BQS; else if (to == 5) r &= ~RT_BKS; }
    b.rights = r;
}

template <bool TRACK = true>
static inline void makeBoard(Board& b, uint32_t mv) {
    const int from = mv & 63, to = (mv >> 6) & 63, moved = (mv >> 12) & 15, cap = (mv >> 16) & 15;
    b.setSq<TRACK>(from, 0);
    b.setSq<TRACK>(to, moved);
    b.stm ^= 1;
    if (moved == WK) b.ksq[0] = (uint8_t)to;
    else if (moved == BK) b.ksq[1] = (uint8_t)to;
    if (moved == WP) { if (to < 6) b.setSq<TRACK>(to, WR); }
    else if (moved == BP) { if (to >= 30) b.setSq<TRACK>(to, BR); }
    else if ((moved & 7) == KING) {
        const int dc = (to % 6) - (from % 6);
        if (dc == 2) { b.setSq<TRACK>(to - 1, (moved & 8) | ROOK); b.setSq<TRACK>(to, moved); }
        else if (dc == -2) { b.setSq<TRACK>(to + 1, b.sq[to - 1]); b.setSq<TRACK>(to - 1, 0); }
    }
    updateRights(b, moved, cap, from, to);
}

// ----------------------------------------------------------- move generation
struct Info { U64 checkers = 0, pinned = 0; };
static const int MAXMOVES = 1024;

static inline bool attackedBy(const Board& b, int c, int s, U64 occ) {
    const int base = c * 8;
    return ((T.knight[s] & b.pcs[base + KNIGHT]) | (T.pawnAtt[c ^ 1][s] & b.pcs[base + PAWN]) |
            (T.king[s] & b.pcs[base + KING]) |
            (rookAtt(s, occ) & (b.pcs[base + ROOK] | b.pcs[base + QUEEN])) |
            (bishopAtt(s, occ) & (b.pcs[base + BISHOP] | b.pcs[base + QUEEN]))) != 0;
}
static inline bool quirkAttacked(const Board& b, int us, int s) {
    const int them = us ^ 1, tb = them * 8;
    const U64 all = b.occ[0] | b.occ[1];
    if (T.pawnAtt[us][s] & b.pcs[tb + PAWN]) return true;           // explicit pawn rule
    if (b.occ[them] & bit(s)) return false;                         // enemy cannot "move" onto own piece
    if (!(all & bit(s))) {                                          // pawn *pushes* count as attacks (quirk)
        const int from = s - (them == 0 ? -6 : 6);
        if (from >= 0 && from < 36 && (b.pcs[tb + PAWN] & bit(from))) return true;
    }
    if (T.knight[s] & b.pcs[tb + KNIGHT]) return true;
    if (rookAtt(s, all) & (b.pcs[tb + ROOK] | b.pcs[tb + QUEEN])) return true;
    if (bishopAtt(s, all) & (b.pcs[tb + BISHOP] | b.pcs[tb + QUEEN])) return true;
    if (T.king[s] & b.pcs[tb + KING]) {                              // king only counts if it may legally step there
        const int tk = b.ksq[them];
        if (!attackedBy(b, us, s, all & ~bit(tk))) return true;
    }
    return false;
}

// COUNT: only count moves.  PSEUDO: ignore checks (but respect pins, safe king moves, no castling)
// == getAllPossibleMoves().  Default == getValidMoves() (minus shuffling / flag bookkeeping).
template <bool COUNT, bool PSEUDO>
static inline int genImpl(const Board& b, uint32_t* out, Info* info) {
    const int us = b.stm, them = us ^ 1;
    const int ks = b.ksq[us];
    const int ub = us * 8, tb = them * 8;
    const U64 ourOcc = b.occ[us], thOcc = b.occ[them], all = ourOcc | thOcc;
    const U64 tP = b.pcs[tb + PAWN], tN = b.pcs[tb + KNIGHT], tK = b.pcs[tb + KING];
    const U64 rq = b.pcs[tb + ROOK] | b.pcs[tb + QUEEN], bq = b.pcs[tb + BISHOP] | b.pcs[tb + QUEEN];

    U64 checkers = (T.knight[ks] & tN) | (T.pawnAtt[us][ks] & tP) | (T.king[ks] & tK);
    checkers |= rookAtt(ks, all) & rq;
    checkers |= bishopAtt(ks, all) & bq;

    U64 pinned = 0;
    U64 pinLine[36];
    U64 snip = (T.rookEmpty[ks] & rq) | (T.bishopEmpty[ks] & bq);
    while (snip) {
        const int s = pop_lsb(snip);
        const U64 bt = T.between[ks][s] & all;
        if (bt && !(bt & (bt - 1)) && (bt & ourOcc)) {
            pinned |= bt;
            pinLine[ctz64(bt)] = T.line[ks][s];
        }
    }
    if (info) { info->checkers = checkers; info->pinned = pinned; }

    int n = 0;
    // ---- king moves: destination must not be attacked (our king is transparent)
    {
        const U64 occK = all ^ bit(ks);
        U64 danger = T.king[b.ksq[them]];
        if (them == 0) danger |= ((tP & NOT_A) >> 7) | ((tP & NOT_F) >> 5);
        else           danger |= (((tP & NOT_A) << 5) | ((tP & NOT_F) << 7)) & FULL36;
        U64 x = tN;  while (x) danger |= T.knight[pop_lsb(x)];
        x = bq;      while (x) danger |= bishopAtt(pop_lsb(x), occK);
        x = rq;      while (x) danger |= rookAtt(pop_lsb(x), occK);
        U64 km = T.king[ks] & ~ourOcc & ~danger;
        if (COUNT) n += popcnt64(km);
        else while (km) { const int to = pop_lsb(km); out[n++] = enc(ks, to, ub + KING, b.sq[to]); }
    }
    U64 mask = ~0ULL;
    int nch = popcnt64(checkers);
    if (!PSEUDO) {
        if (nch >= 2) return n;
        if (nch == 1) mask = checkers | T.between[ks][ctz64(checkers)];
    }
    const U64 allowed = mask & ~ourOcc;

    // ---- pawns: bulk (shift based) for unpinned pawns, per-pawn for pinned ones
    {
        const int fwd = us == 0 ? -6 : 6, pm = ub + PAWN;
        const U64 pw = b.pcs[pm], pf = pw & ~pinned;
        U64 push, capL, capR;
        if (us == 0) {
            push = (pf >> 6) & ~all & mask;
            capL = ((pf & NOT_A) >> 7) & thOcc & mask;
            capR = ((pf & NOT_F) >> 5) & thOcc & mask;
        } else {
            push = ((pf << 6) & FULL36) & ~all & mask;
            capL = (((pf & NOT_A) << 5) & FULL36) & thOcc & mask;
            capR = (((pf & NOT_F) << 7) & FULL36) & thOcc & mask;
        }
        if (COUNT) n += popcnt64(push) + popcnt64(capL) + popcnt64(capR);
        else {
            const int dL = us == 0 ? -7 : 5, dR = us == 0 ? -5 : 7;   // to = from + d
            while (push) { const int t = pop_lsb(push); out[n++] = enc(t - fwd, t, pm, 0); }
            while (capL) { const int t = pop_lsb(capL); out[n++] = enc(t - dL, t, pm, b.sq[t]); }
            while (capR) { const int t = pop_lsb(capR); out[n++] = enc(t - dR, t, pm, b.sq[t]); }
        }
        U64 x = pw & pinned;
        while (x) {
            const int s = pop_lsb(x);
            const U64 m = mask & pinLine[s];
            const int t = s + fwd;
            if ((unsigned)t < 36 && !((all >> t) & 1) && ((m >> t) & 1)) {
                if (COUNT) ++n; else out[n++] = enc(s, t, pm, 0);
            }
            U64 caps = T.pawnAtt[us][s] & thOcc & m;
            if (COUNT) n += popcnt64(caps);
            else while (caps) { const int to = pop_lsb(caps); out[n++] = enc(s, to, pm, b.sq[to]); }
        }
    }
    // ---- knights (a pinned knight can never move)
    {
        U64 x = b.pcs[ub + KNIGHT] & ~pinned;
        while (x) {
            const int s = pop_lsb(x);
            U64 t = T.knight[s] & allowed;
            if (COUNT) n += popcnt64(t);
            else while (t) { const int to = pop_lsb(t); out[n++] = enc(s, to, ub + KNIGHT, b.sq[to]); }
        }
    }
    // ---- bishops / rooks / queens
#define DC_SLIDER(PT, ATT)                                                                   \
    {                                                                                        \
        U64 x = b.pcs[ub + (PT)];                                                            \
        while (x) {                                                                          \
            const int s = pop_lsb(x);                                                        \
            U64 t = (ATT) & allowed;                                                         \
            if ((pinned >> s) & 1) t &= pinLine[s];                                          \
            if (COUNT) n += popcnt64(t);                                                     \
            else while (t) { const int to = pop_lsb(t); out[n++] = enc(s, to, ub + (PT), b.sq[to]); } \
        }                                                                                    \
    }
    DC_SLIDER(BISHOP, bishopAtt(s, all))
    DC_SLIDER(ROOK, rookAtt(s, all))
    DC_SLIDER(QUEEN, (bishopAtt(s, all) | rookAtt(s, all)))
#undef DC_SLIDER

    if (!PSEUDO && nch == 0) {
        const int r = b.rights;
        const int kingside = us == 0 ? (r & RT_WKS) : (r & RT_BKS);
        const int queenside = us == 0 ? (r & RT_WQS) : (r & RT_BQS);
        const int c = ks % 6;
        if (kingside && c == 3 && b.sq[ks + 1] == EMPTY &&
            !quirkAttacked(b, us, ks + 1) && !quirkAttacked(b, us, ks + 2)) {
            //if (COUNT) ++n; else out[n++] = enc(ks, ks + 2, ub + KING, b.sq[ks + 2]);
            if (COUNT) ++n; else out[n++] = enc(ks, ks + 2, ub + KING, 0);
        }
        if (queenside && c >= 2 && b.sq[ks - 1] == EMPTY && b.sq[ks - 2] == EMPTY &&
            !quirkAttacked(b, us, ks - 1) && !quirkAttacked(b, us, ks - 2)) {
            if (COUNT) ++n; else out[n++] = enc(ks, ks - 2, ub + KING, b.sq[ks - 2]);
        }
    }
    return n;
}

static inline int genLegal(const Board& b, uint32_t* out, Info* info = nullptr) { return genImpl<false, false>(b, out, info); }
static inline int countLegal(const Board& b) { return genImpl<true, false>(b, nullptr, nullptr); }
static inline int genPseudo(const Board& b, uint32_t* out) { return genImpl<false, true>(b, out, nullptr); }

// ---------------------------------------------------------------------- perft
static inline uint64_t perft(const Board& b, int depth) {
    if (depth <= 0) return 1;
    if (depth == 1) return (uint64_t)countLegal(b);
    uint32_t mv[MAXMOVES];
    const int n = genLegal(b, mv);
    uint64_t total = 0;
    for (int i = 0; i < n; ++i) {
        Board c = b;
        makeBoard<false>(c, mv[i]);
        total += perft(c, depth - 1);
    }
    return total;
}

// ----------------------------------------------------- game (board + history)
struct Undo { uint32_t mv; uint64_t hash; uint16_t base; uint8_t rights; };

struct Game {
    Board b;
    uint8_t rights0 = 0;               // rights of the initial position (bottom of castleRightsLog)
    std::vector<Undo> hist;            // one entry per move made (== moveLog + castleRightsLog + game_log)
    bool checkMate = false, staleMate = false, draw = false, threefold = false;
    bool illegal = false, inCheck = false;

    Game() { hist.reserve(256); }
    bool load(const uint8_t* bd, int side) {
        hist.clear();
        if (!b.load(bd, side)) return false;
        rights0 = b.rights;
        checkMate = staleMate = draw = threefold = illegal = inCheck = false;
        return true;
    }

    // ChessEngine.makeMove
    inline void make(uint32_t mv) {
        const int moved = (mv >> 12) & 15, cap = (mv >> 16) & 15;
        b.ntouched = 0;
        makeBoard(b, mv);
        const bool irrev = (moved & 7) == PAWN || (cap && (cap >> 3) != (moved >> 3));
        const size_t i = hist.size();
        const uint16_t base = irrev ? (uint16_t)i : (i ? hist.back().base : 0);
        int count = 1;
        for (size_t j = base; j < i; ++j) count += hist[j].hash == b.hash;
        if (count == 3) threefold = true;
        draw = popcnt64(b.occ[0] | b.occ[1]) == 2 && b.pcs[WK] && b.pcs[BK];
        hist.push_back(Undo{mv, b.hash, base, b.rights});
    }

    inline bool unmake() {
        if (hist.empty()) return false;
        const uint32_t mv = hist.back().mv;
        hist.pop_back();
        const int from = mv & 63, to = (mv >> 6) & 63, moved = (mv >> 12) & 15, cap = (mv >> 16) & 15;
        b.ntouched = 0;
        b.setSq(from, moved);
        b.setSq(to, cap);
        b.stm ^= 1;
        if (moved == WK) b.ksq[0] = (uint8_t)from;
        else if (moved == BK) b.ksq[1] = (uint8_t)from;
        b.rights = hist.empty() ? rights0 : hist.back().rights;
        if ((moved & 7) == KING) {
            const int dc = (to % 6) - (from % 6);
            if (dc == 2) { b.setSq(to, b.sq[to - 1]); b.setSq(to - 1, 0); }
            else if (dc == -2) { b.setSq(to - 1, b.sq[to + 1]); b.setSq(to + 1, 0); }
        }
        checkMate = staleMate = draw = threefold = false;
        return true;
    }
};

// ---------------------------------------------- multi-threaded / hashed perft
#ifndef DC_NO_THREADS
// Splits the tree at ply 2 into independent tasks that worker threads pull dynamically.
static inline uint64_t perftParallel(const Board& b, int depth, int nthreads) {
    if (nthreads <= 1 || depth < 3) return perft(b, depth);
    std::vector<Board> tasks;
    uint32_t m1[MAXMOVES], m2[MAXMOVES];
    const int n1 = genLegal(b, m1);
    for (int i = 0; i < n1; ++i) {
        Board c = b; makeBoard<false>(c, m1[i]);
        const int n2 = genLegal(c, m2);
        for (int j = 0; j < n2; ++j) { Board d = c; makeBoard<false>(d, m2[j]); tasks.push_back(d); }
    }
    std::atomic<size_t> next(0);
    std::vector<uint64_t> part((size_t)nthreads, 0);
    std::vector<std::thread> th;
    for (int t = 0; t < nthreads; ++t)
        th.emplace_back([&, t]() {
            uint64_t sum = 0;
            for (;;) {
                const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= tasks.size()) break;
                sum += perft(tasks[i], depth - 2);
            }
            part[(size_t)t] = sum;
        });
    for (auto& x : th) x.join();
    uint64_t total = 0;
    for (uint64_t v : part) total += v;
    return total;
}
#endif

// Perft with a transposition table (exact node counts, but identical sub-trees are only searched once).
struct PerftTT {
    struct E { U64 key, cnt; };
    std::vector<E> t;
    U64 mask;
    explicit PerftTT(int bits = 22) : t((size_t)1 << bits, E{0, 0}), mask(((U64)1 << bits) - 1) {}
    static inline U64 mix(U64 z) { z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL; return z ^ (z >> 31); }
    uint64_t run(const Board& b, int depth) {
        if (depth <= 0) return 1;
        if (depth == 1) return (uint64_t)countLegal(b);
        const U64 key = b.hash ^ mix((U64)b.stm | ((U64)b.rights << 1) | ((U64)depth << 8));
        E& e = t[key & mask];
        if (e.key == key) return e.cnt;
        uint32_t mv[MAXMOVES];
        Board nb = b;
        const int n = genLegal(nb, mv);
        uint64_t total = 0;
        for (int i = 0; i < n; ++i) {
            Board c = b; c.ntouched = 0;
            makeBoard<true>(c, mv[i]);
            total += run(c, depth - 1);
        }
        E& e2 = t[key & mask];
        e2.key = key; e2.cnt = total;
        return total;
    }
};

}  // namespace dc
