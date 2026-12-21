#include "allocator.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define ALIGN 16
#define MIN_PAYLOAD 16

/* Заголовок и хвост блока. В них лежит размер блока и признак
   свободен/занят. По хвосту можно подняться к началу предыдущего блока. */
typedef struct BlockHead {
    size_t size;      /* размер, который просил пользователь */
    size_t cap;       /* выровненная ёмкость под данные */
    int free;         /* 1 - свободен */
    int pad;
    void *owner;      /* менеджер, который выдал блок */
} BlockHead;

typedef struct BlockFoot {
    size_t cap;
    size_t pad;
} BlockFoot;

typedef struct Manager {
    char *base;       /* начало области с первым заголовком */
    size_t total;     /* размер области */
    int fit;          /* режим подбора блока */
    void *parent;     /* откуда взята память под сам менеджер */
    allocate_implementation alloc_fn;
    deallocate_implementation free_fn;
    void *self;       /* указатель для возврата памяти */
} Manager;

static size_t align_up(size_t x) {
    return (x + ALIGN - 1) & ~(size_t)(ALIGN - 1);
}

static BlockHead *first_block(Manager *m) {
    return (BlockHead *)m->base;
}

static BlockHead *next_block(BlockHead *h) {
    return (BlockHead *)((char *)h + sizeof(BlockHead) + h->cap + sizeof(BlockFoot));
}

static BlockFoot *foot_of(BlockHead *h) {
    return (BlockFoot *)((char *)h + sizeof(BlockHead) + h->cap);
}

static void write_head(BlockHead *h, size_t size, size_t cap, int free, void *owner) {
    h->size = size;
    h->cap = cap;
    h->free = free;
    h->owner = owner;
    h->pad = 0;
    BlockFoot *f = foot_of(h);
    f->cap = cap;
    f->pad = 0;
}

static int walk_ok(Manager *m, BlockHead *h) {
    if ((char *)h < m->base) {
        return 0;
    }
    if ((char *)h + sizeof(BlockHead) > m->base + m->total) {
        return 0;
    }
    if (sizeof(BlockHead) + h->cap + sizeof(BlockFoot) > (size_t)(m->base + m->total - (char *)h)) {
        return 0;
    }
    return 1;
}

int allocator_init(allocator_context init_context, allocator_context *to_init,
                   allocate_implementation allocate,
                   deallocate_implementation deallocate,
                   size_t available_space_size,
                   allocator_fit_mode initial_fit_mode) {
    if (!to_init || available_space_size < 256) {
        return -1;
    }

    size_t need = sizeof(Manager) + available_space_size + ALIGN;
    void *mem;
    if (init_context == NULL) {
        mem = malloc(need);
    } else {
        if (!allocate) {
            return -1;
        }
        mem = allocate(init_context, need);
    }
    if (!mem) {
        return -1;
    }

    Manager *m = (Manager *)mem;
    m->base = (char *)mem + sizeof(Manager);
    m->base = (char *)align_up((uintptr_t)m->base);
    m->total = available_space_size;
    m->fit = initial_fit_mode;
    m->parent = init_context;
    m->alloc_fn = allocate;
    m->free_fn = deallocate;
    m->self = mem;

    size_t cap = align_up(m->total - sizeof(BlockHead) - sizeof(BlockFoot));
    cap = (cap / ALIGN) * ALIGN;
    if (cap < MIN_PAYLOAD) {
        if (init_context == NULL) {
            free(mem);
        } else if (deallocate) {
            deallocate(init_context, mem);
        }
        return -1;
    }

    BlockHead *h = first_block(m);
    write_head(h, cap, cap, 1, m);
    *to_init = m;
    return 0;
}

int allocator_deinit(allocator_context *to_deinit) {
    if (!to_deinit || !*to_deinit) {
        return -1;
    }
    Manager *m = (Manager *)*to_deinit;
    void *self = m->self;
    void *parent = m->parent;
    deallocate_implementation fn = m->free_fn;
    if (parent == NULL) {
        free(self);
    } else if (fn) {
        fn(parent, self);
    }
    *to_deinit = NULL;
    return 0;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set) {
    if (!target) {
        return -1;
    }
    Manager *m = (Manager *)target;
    if (to_set != ALLOCATOR_FIT_MODE_FIRST && to_set != ALLOCATOR_FIT_MODE_BEST &&
        to_set != ALLOCATOR_FIT_MODE_WORST) {
        return -1;
    }
    m->fit = to_set;
    return 0;
}

int allocator_malloc(allocator_context context, size_t block_size,
                     allocator_block *result_target) {
    if (!context || !result_target || block_size == 0) {
        return -1;
    }
    Manager *m = (Manager *)context;
    size_t cap = align_up(block_size);
    if (cap < MIN_PAYLOAD) {
        cap = MIN_PAYLOAD;
    }

    BlockHead *best = NULL;
    BlockHead *h = first_block(m);
    while (walk_ok(m, h)) {
        if (h->free && h->cap >= cap) {
            if (m->fit == ALLOCATOR_FIT_MODE_FIRST) {
                best = h;
                break;
            }
            if (!best) {
                best = h;
            } else if (m->fit == ALLOCATOR_FIT_MODE_BEST && h->cap < best->cap) {
                best = h;
            } else if (m->fit == ALLOCATOR_FIT_MODE_WORST && h->cap > best->cap) {
                best = h;
            }
        }
        BlockHead *n = next_block(h);
        if ((char *)n <= (char *)h) {
            break;
        }
        h = n;
    }
    if (!best) {
        return -1;
    }

    /* Если остатка хватает на ещё один блок, делим блок на два. */
    if (best->cap >= cap + sizeof(BlockHead) + sizeof(BlockFoot) + MIN_PAYLOAD) {
        size_t old_cap = best->cap;
        size_t rest = old_cap - cap - sizeof(BlockHead) - sizeof(BlockFoot);
        BlockHead *right = (BlockHead *)((char *)best + sizeof(BlockHead) + cap + sizeof(BlockFoot));
        write_head(right, rest, rest, 1, m);
        best->cap = cap;
    }

    best->free = 0;
    best->size = block_size;
    write_head(best, block_size, best->cap, 0, m);
    *result_target = (void *)(best + 1);
    return 0;
}

int allocator_free(allocator_context context, allocator_block *to_deallocate) {
    if (!context || !to_deallocate || !*to_deallocate) {
        return -1;
    }
    Manager *m = (Manager *)context;
    BlockHead *h = (BlockHead *)*to_deallocate - 1;
    if (h->owner != m) {
        return -1; /* блок выдан другим менеджером */
    }
    if (h->free) {
        return -1;
    }

    write_head(h, h->cap, h->cap, 1, m);

    /* Склеиваем со следующим блоком. */
    BlockHead *n = next_block(h);
    if ((char *)n < m->base + m->total && walk_ok(m, n) && n->free) {
        size_t cap = h->cap + sizeof(BlockHead) + sizeof(BlockFoot) + n->cap;
        write_head(h, cap, cap, 1, m);
    }

    /* Склеиваем с предыдущим, если он свободен. */
    if ((char *)h > m->base) {
        BlockFoot *pf = (BlockFoot *)((char *)h - sizeof(BlockFoot));
        BlockHead *prev = (BlockHead *)((char *)h - sizeof(BlockHead) - pf->cap - sizeof(BlockFoot));
        if ((char *)prev >= m->base && walk_ok(m, prev) && prev->free) {
            size_t cap = prev->cap + sizeof(BlockHead) + sizeof(BlockFoot) + h->cap;
            write_head(prev, cap, cap, 1, m);
        }
    }

    *to_deallocate = NULL;
    return 0;
}

int allocator_dump(allocator_context const custom_manager,
                   void (*block_dump_callback)(allocator_context const custom_manager,
                                               void const *block_local_address_shift,
                                               size_t block_size,
                                               allocator_block_state block_state)) {
    if (!custom_manager || !block_dump_callback) {
        return -1;
    }
    Manager *m = (Manager *)custom_manager;
    BlockHead *h = first_block(m);
    while (walk_ok(m, h)) {
        const void *addr = (const void *)((char *)(h + 1) - m->base);
        allocator_block_state st = h->free ? ALLOCATOR_BLOCK_STATE_ANCILLARY
                                           : ALLOCATOR_BLOCK_STATE_OCCUPIED;
        block_dump_callback(m, addr, h->size, st);
        BlockHead *n = next_block(h);
        if ((char *)n <= (char *)h) {
            break;
        }
        h = n;
    }
    return 0;
}

void *allocator_base(allocator_context context) {
    if (!context) {
        return NULL;
    }
    return ((Manager *)context)->base;
}

void allocator_tags_dump(allocator_context context) {
    if (!context) {
        return;
    }
    Manager *m = (Manager *)context;
    BlockHead *h = first_block(m);
    while (walk_ok(m, h)) {
        BlockFoot *f = foot_of(h);
        printf("блок %p: size=%zu cap=%zu %s | head=%zu foot=%zu\n",
               (void *)((char *)(h + 1) - m->base), h->size, h->cap,
               h->free ? "свободен" : "занят", h->cap, f->cap);
        BlockHead *n = next_block(h);
        if ((char *)n <= (char *)h) {
            break;
        }
        h = n;
    }
}
