/* The register allocator for optimized code.

   Every instruction has four positions: operands are read at 0, registers are
   clobbered at 1, results are written at 2. A value occupies the positions from
   its definition to its last use, block by block. Phis and their operands share
   a register when their ranges do not overlap. The groups that arise are given
   registers in order of use density; each register keeps a bitmap of occupied
   positions, so testing for a conflict only looks at a few words. */

typedef struct RCC_Seg { int from, to, next; } RCC_Seg;
typedef struct { int64_t prio; int v; } RCC_Cand;

static int RCC_hits(const uint64_t *m, int from, int to) {
    int a = from >> 6, b = (to - 1) >> 6;
    uint64_t x = ~(uint64_t)0 << (from & 63), y = ~(uint64_t)0 >> (63 - ((to - 1) & 63));
    if (a == b) return (m[a] & x & y) != 0;
    if (m[a] & x || m[b] & y) return 1;
    while (++a < b) if (m[a]) return 1;
    return 0;
}

static void RCC_fill(uint64_t *m, int from, int to) {
    int a = from >> 6, b = (to - 1) >> 6;
    uint64_t x = ~(uint64_t)0 << (from & 63), y = ~(uint64_t)0 >> (63 - ((to - 1) & 63));
    if (a == b) { m[a] |= x & y; return; }
    m[a] |= x;
    m[b] |= y;
    while (++a < b) m[a] = ~(uint64_t)0;
}

static int RCC_conflict(RCC_State *S, const uint64_t *m, int seg) {
    for (; seg; seg = S->seg[seg].next) if (RCC_hits(m, S->seg[seg].from, S->seg[seg].to)) return 1;
    return 0;
}

static void RCC_occupy(RCC_State *S, uint64_t *m, int seg) {
    for (; seg; seg = S->seg[seg].next) RCC_fill(m, S->seg[seg].from, S->seg[seg].to);
}

static void RCC_addseg(RCC_State *S, int *head, int from, int to) {
    RCC_GROW(S, S->seg, S->nseg, S->cseg);
    S->seg[S->nseg].from = from;
    S->seg[S->nseg].to = to;
    S->seg[S->nseg].next = *head;
    *head = S->nseg++;
}

/* Gives every edge that needs phi moves a block to put them in. */
static void RCC_splitedges(RCC_State *S, RCC_Func *f) {
    int b, e, i, j, s, *p;
    for (b = f->entry; b; b = f->blk[b].next) {
        if (RCC_I(f->blk[b].last)->op == RCC_JMP) continue;
        for (i = 0; (p = RCC_succ(f, b, i)) != NULL; i++) {
            s = *p;
            if (!s || RCC_I(f->blk[s].first)->op != RCC_PHI) continue;
            e = RCC_newblk(S);
            S->cur = e;
            RCC_jmp(S, s);
            for (j = i; (p = RCC_succ(f, b, j)) != NULL; j++) if (*p == s) *p = e;
            for (j = 0; j < f->blk[s].npred; j++) if (f->pool[f->blk[s].pred + j] == b) f->pool[f->blk[s].pred + j] = e;
            j = RCC_poolget(S, 1);
            f->pool[j] = b;
            f->blk[e].pred = j;
            f->blk[e].npred = f->blk[e].live = 1;
            f->blk[e].depth = f->blk[b].depth < f->blk[s].depth ? f->blk[b].depth : f->blk[s].depth;
            /* the moves go right after the branch, unless the other way continues
               there within the same loop */
            j = f->blk[b].next;
            if (i < 2 && j && f->blk[b].succ[!i] == j && f->blk[j].depth >= f->blk[b].depth && f->blk[j].npred == 1) j = f->tail;
            else j = b;
            f->blk[e].next = f->blk[j].next;
            f->blk[j].next = e;
            if (f->tail == j) f->tail = e;
        }
    }
}

/* Marks comparisons that all their users can absorb, and loads that their only
   user can. */
static void RCC_foldops(RCC_State *S, RCC_Func *f, int *pos) {
    int b, v, k, x, n = 0, write = 0, *test = RCC_alloc(S, &S->tmp, (size_t)f->nins * sizeof *test);
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next)
            if (f->ins[v].op == RCC_BR || f->ins[v].op == RCC_SELECT) test[f->ins[v].a]++;
    for (b = f->entry; b; b = f->blk[b].next, write = n)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v], *l;
            pos[v] = ++n;
            i->fl &= (uint8_t)~RCC_FOLDED;
            if (i->op == RCC_BR || i->op == RCC_SELECT) {
                l = &f->ins[i->a];
                if (RCC_iscmp(l->op) && l->uses == test[i->a] &&
                    ((pos[i->a] > write && l->bb == b) || !((f->ins[l->a].fl | f->ins[l->b].fl) & RCC_FOLDED))) l->fl |= RCC_FOLDED;
            } else if (i->op < RCC_PHI && i->b && !(RCC_iscmp(i->op) && i->uses > 1)) {
                for (k = 1; k >= 0; k--) {
                    x = k ? i->b : i->a;
                    l = &f->ins[x];
                    if (l->op != RCC_LOAD || l->uses != 1 || l->fl & RCC_VOL || l->bb != b || l->mt != l->ty || pos[x] <= write || !S->A->fold(S, i, k)) continue;
                    l->fl |= RCC_FOLDED;
                    break;
                }
            } else if (i->op >= RCC_STORE && i->op < RCC_JMP) {
                write = n;
            }
        }
}

static int RCC_group(int *rep, int v) {
    while (rep[v]) { if (rep[rep[v]]) rep[v] = rep[rep[v]]; v = rep[v]; }
    return v;
}

static int RCC_bycand(const void *a, const void *b) {
    const RCC_Cand *x = a, *y = b;
    if (x->prio != y->prio) return x->prio < y->prio ? 1 : -1;
    return x->v - y->v;
}

/* A stack home whose positions are free. */
static int RCC_findhome(RCC_State *S, int seg, int ty, int words) {
    int i;
    struct RCC_Home *h;
    if (!S->f->twice)
        for (i = S->nhome - 1; i >= 0 && i > S->nhome - 40; i--) {
            h = &S->homes[i];
            if (h->wide == (ty >= RCC_LD) && !RCC_conflict(S, h->occ, seg)) { RCC_occupy(S, h->occ, seg); return h->off; }
        }
    RCC_GROW(S, S->homes, S->nhome, S->chome);
    h = &S->homes[S->nhome++];
    h->wide = ty >= RCC_LD;
    h->off = RCC_framealloc(S, h->wide ? 16 : 8, h->wide ? 16 : 8);
    h->occ = RCC_alloc(S, &S->tmp, (size_t)words * 8);
    RCC_occupy(S, h->occ, seg);
    return h->off;
}

/* The block a jump to b ends up in, if the blocks on the way need no code. */
static int RCC_landing(RCC_State *S, int b) {
    RCC_Func *f = S->f;
    int n, v, k, s;
    for (n = 0; n < 8; n++) {
        for (v = f->blk[b].first; RCC_I(v)->op == RCC_NOP && v; v = RCC_I(v)->next) {}
        s = f->blk[b].succ[0];
        if (RCC_I(v)->op != RCC_JMP || s == b || f->blk[b].addrtaken) break;
        for (k = 0; k < f->blk[s].npred && f->pool[f->blk[s].pred + k] != b; k++) {}
        if (k < f->blk[s].npred)
            for (v = f->blk[s].first; RCC_I(v)->op == RCC_PHI; v = RCC_I(v)->next) {
                int x = f->pool[RCC_I(v)->b + k];
                if (S->loc[v] != RCC_NOLOC && (RCC_isleaf(RCC_I(x)->op) || S->loc[x] != S->loc[v])) return b;
            }
        b = s;
    }
    return b;
}

static void RCC_regalloc(RCC_State *S, RCC_Func *f) {
    int *pos, *rep, *seg, *hint, *head, *from, *to, *stampi, *stampo, *stk, *usep, *useb, *usen;
    int b, v, k, n = 0, m = 0, words, nu = 1, sp, c, r, x, g, i, *p, ops[300];
    int64_t *weight, w;
    uint64_t *occ[64], *calls, *scratch, m64, safe;
    RCC_Cand *cand;
    S->nseg = 1;
    S->nhome = 0;
    RCC_splitedges(S, f);
#define RCC_ARR(p, n) (p = RCC_alloc(S, &S->tmp, (size_t)(n) * sizeof *(p)))
    RCC_ARR(pos, f->nins);
    RCC_foldops(S, f, pos);
    RCC_ARR(rep, f->nins);
    RCC_ARR(seg, f->nins);
    RCC_ARR(hint, f->nins);
    RCC_ARR(head, f->nins);
    RCC_ARR(weight, f->nins);
    RCC_ARR(from, f->nblk);
    RCC_ARR(to, f->nblk);
    RCC_ARR(stampi, f->nblk);
    RCC_ARR(stampo, f->nblk);
    RCC_ARR(stk, f->nblk);
    for (b = f->entry; b; b = f->blk[b].next) { /* number the positions */
        f->blk[b].label = -1;
        from[b] = 4 * n;
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            pos[v] = q->op == RCC_PHI ? from[b] : 4 * n++;
            m += q->op == RCC_PHI || q->op == RCC_CALL || q->op == RCC_RET ? q->c + 1 : 6;
        }
        if (4 * n == from[b]) n++;
        to[b] = 4 * n;
    }
    words = n / 16 + 1;
    RCC_ARR(calls, words);
    RCC_ARR(scratch, words);
    memset(occ, 0, sizeof occ);
    RCC_ARR(usen, m + 1);
    RCC_ARR(usep, m + 1);
    RCC_ARR(useb, m + 1);
    /* collect the uses of every value, and what instructions clobber */
    for (b = f->entry; b; b = f->blk[b].next) {
        w = (int64_t)1 << 3 * (f->blk[b].depth > 7 ? 7 : f->blk[b].depth);
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            if (q->fl & RCC_FOLDED) continue;
            if (q->op == RCC_PHI) {
                for (k = 0; k < q->c; k++) {
                    x = f->pool[q->b + k];
                    if (RCC_isleaf(f->ins[x].op)) continue;
                    usep[nu] = to[useb[nu] = f->pool[f->blk[b].pred + k]] - 4;
                    usen[nu] = head[x];
                    head[x] = nu++;
                }
                weight[v] += w;
                continue;
            }
            k = RCC_opnds(S, v, ops, 290);
            while (k--) {
                usep[nu] = pos[v];
                useb[nu] = b;
                usen[nu] = head[ops[k]];
                head[ops[k]] = nu++;
                weight[ops[k]] += w;
            }
            weight[v] += w;
            if (q->op == RCC_CALL || q->op == RCC_RET)
                for (k = 0; k < q->c; k++)
                    if (f->arg[q->b + k].reg >= 0 && !hint[f->arg[q->b + k].v]) hint[f->arg[q->b + k].v] = f->arg[q->b + k].reg + 1;
            if (q->op == RCC_PARAM) hint[v] = (int)q->imm + 1;
            m64 = S->A->clobbers(S, q);
            if (q->op == RCC_CALL) {
                RCC_fill(calls, pos[v] + 1, pos[v] + 2);
                hint[v] = RCC_isfp(q->ty) ? 33 : 1;
            } else {
                for (r = 0; m64; r++, m64 >>= 1)
                    if (m64 & 1) { if (!occ[r]) RCC_ARR(occ[r], words); RCC_fill(occ[r], pos[v] + 1, pos[v] + 2); }
            }
        }
    }
    /* walk from every use back to the definition */
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            int start = f->ins[v].op == RCC_PHI ? pos[v] : pos[v] + 2, end = start + 1;
            if (!RCC_hasres(&f->ins[v]) || f->ins[v].fl & RCC_FOLDED || (f->ins[v].op == RCC_PARAM && !head[v])) continue;
            sp = 0;
            for (k = head[v]; k; k = usen[k]) {
                x = useb[k];
                if (x == b && usep[k] >= pos[v]) { if (usep[k] + 1 > end) end = usep[k] + 1; continue; }
                RCC_addseg(S, &seg[v], from[x], usep[k] + 1);
                if (stampi[x] != v) { stampi[x] = v; stk[sp++] = x; }
                while (sp) {
                    x = stk[--sp];
                    for (i = 0; i < f->blk[x].npred; i++) {
                        g = f->pool[f->blk[x].pred + i];
                        if (g == b) { end = to[b]; continue; }
                        if (stampo[g] == v) continue;
                        stampo[g] = v;
                        RCC_addseg(S, &seg[v], from[g], to[g]);
                        if (stampi[g] != v) { stampi[g] = v; stk[sp++] = g; }
                    }
                }
            }
            RCC_addseg(S, &seg[v], start, end);
            m++;
        }
    /* join phis with their operands */
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; f->ins[v].op == RCC_PHI; v = f->ins[v].next) {
            RCC_occupy(S, scratch, seg[g = RCC_group(rep, v)]);
            for (k = 0; k < f->ins[v].c; k++) {
                x = f->pool[f->ins[v].b + k];
                if (RCC_isleaf(f->ins[x].op) || (c = RCC_group(rep, x)) == g || RCC_conflict(S, scratch, seg[c])) continue;
                RCC_occupy(S, scratch, seg[c]);
                for (i = seg[c]; S->seg[i].next; i = S->seg[i].next) {}
                S->seg[i].next = seg[g];
                seg[g] = seg[c];
                weight[g] += weight[c];
                if (!hint[g]) hint[g] = hint[c];
                rep[c] = g;
            }
            for (i = seg[g]; i; i = S->seg[i].next)
                for (k = S->seg[i].from >> 6; k <= (S->seg[i].to - 1) >> 6; k++) scratch[k] = 0;
        }
    /* order the groups by how often they are used per position they occupy */
    RCC_ARR(cand, m + 1);
    n = 0;
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            int64_t len = 0;
            if (!seg[v] || rep[v]) continue;
            for (i = seg[v]; i; i = S->seg[i].next) len += S->seg[i].to - S->seg[i].from;
            cand[n].prio = weight[v] * 4096 / len;
            cand[n++].v = v;
        }
    qsort(cand, (size_t)n, sizeof *cand, RCC_bycand);
    for (k = 0; k < n; k++) {
        const uint8_t *o;
        int ty, cross, h;
        v = cand[k].v;
        ty = f->ins[v].ty;
        if (ty == RCC_LD) { S->loc[v] = RCC_findhome(S, seg[v], ty, words); continue; }
        cross = RCC_conflict(S, calls, seg[v]);
        safe = ty == RCC_V128 ? S->A->wide : S->A->callee;
        o = RCC_isfp(ty) ? S->A->forder : S->A->iorder;
        h = hint[v] - 1;
        for (r = 0; r < 2; r++) { /* the given hint, then the register of the first operand */
            const uint8_t *q;
            for (q = o; *q != 255 && *q != h; q++) {}
            if (*q == h && !(cross && !(safe >> h & 1)) && !(occ[h] && RCC_conflict(S, occ[h], seg[v])) &&
                (!(S->A->callee >> h & 1) || S->usedcallee >> h & 1)) break;
            if (r) { r = 2; break; }
            x = f->ins[v].op == RCC_PHI || f->ins[v].op == RCC_CALL || f->ins[v].op == RCC_PARAM ? 0 : f->ins[v].a;
            h = x ? S->loc[RCC_group(rep, x)] : -1;
            if (h == RCC_NOLOC || h < 0) h = 254;
        }
        if (r >= 2) {
            for (; *o != 255; o++) {
                h = *o;
                if (cross && !(safe >> h & 1)) continue;
                if (occ[h] && RCC_conflict(S, occ[h], seg[v])) continue;
                /* saving and restoring another register must be worth it */
                if (S->A->callee >> h & 1 && !(S->usedcallee >> h & 1) && weight[v] < 3) continue;
                break;
            }
            if (*o == 255) { S->loc[v] = RCC_findhome(S, seg[v], ty, words); continue; }
        }
        S->loc[v] = h;
        if (!occ[h]) RCC_ARR(occ[h], words);
        RCC_occupy(S, occ[h], seg[v]);
        if (S->A->callee >> h & 1) S->usedcallee |= (uint64_t)1 << h;
        x = f->ins[v].op == RCC_PHI || f->ins[v].op == RCC_CALL || f->ins[v].op == RCC_PARAM ? 0 : f->ins[v].a;
        if (x && !hint[x = RCC_group(rep, x)]) hint[x] = h + 1;
    }
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            if (rep[v]) S->loc[v] = S->loc[RCC_group(rep, v)];
            if (q->op == RCC_LOAD && q->fl & RCC_FOLDED && q->b) {
                /* an absorbed load has only one scratch register for its address */
                k = RCC_group(rep, q->a);
                x = RCC_group(rep, q->b);
                if ((f->ins[k].op == RCC_ADDR || S->loc[k] < 0) && (S->loc[x] < 0 || RCC_isleaf(f->ins[x].op))) {
                    q->fl &= (uint8_t)~RCC_FOLDED;
                    S->loc[v] = RCC_home(S, q->ty);
                }
            }
        }
    /* jumps go straight to the code they reach */
    for (b = f->entry; b; b = f->blk[b].next)
        for (i = 0; (p = RCC_succ(f, b, i)) != NULL; i++) {
            if (!*p || (f->ins[f->blk[b].last].op == RCC_JMP && f->ins[f->blk[*p].first].op == RCC_PHI) || (x = RCC_landing(S, *p)) == *p) continue;
            while (S->nland + 3 > S->cland) S->land = RCC_grow(S, S->land, &S->cland, sizeof *S->land);
            S->land[S->nland++] = b;
            S->land[S->nland++] = i;
            S->land[S->nland++] = *p;
            *p = x;
        }
    RCC_reach(S, f);
#undef RCC_ARR
}
