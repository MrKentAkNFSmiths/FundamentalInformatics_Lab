#include "allocator.h"
#include "vector.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 64

typedef struct {
    void *p;
    size_t n;
    int used;
} Slot;

static Slot slots[SLOTS];
static allocator_context mem;
static Vector list;

static int parse_fit(const char *s, allocator_fit_mode *out) {
    if (!strcmp(s, "first")) {
        *out = ALLOCATOR_FIT_MODE_FIRST;
    } else if (!strcmp(s, "best")) {
        *out = ALLOCATOR_FIT_MODE_BEST;
    } else if (!strcmp(s, "worst")) {
        *out = ALLOCATOR_FIT_MODE_WORST;
    } else {
        return -1;
    }
    return 0;
}

static const char *fit_name(int f) {
    if (f == ALLOCATOR_FIT_MODE_BEST) {
        return "best";
    }
    if (f == ALLOCATOR_FIT_MODE_WORST) {
        return "worst";
    }
    return "first";
}

static void dump_short(allocator_context m, void const *a, size_t n, allocator_block_state st) {
    (void)m;
    (void)st;
    printf("[%p|%zu]\n", a, n);
}

static void dump_full(allocator_context m, void const *a, size_t n, allocator_block_state st) {
    (void)m;
    printf("[%p|%zu] %s\n", a, n, st == ALLOCATOR_BLOCK_STATE_OCCUPIED ? "занят" : "свободен");
}

static int load_commands(Vector *v, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("не открыт файл: %s\n", path);
        return -1;
    }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *cmd = strtok(line, " \t\r\n");
        if (!cmd) {
            continue;
        }
        if (!strcmp(cmd, "add")) {
            char *id = strtok(NULL, " \t\r\n");
            char *name = strtok(NULL, " \t\r\n");
            char *surname = strtok(NULL, " \t\r\n");
            char *birthday = strtok(NULL, " \t\r\n");
            if (!id || !name || !surname || !birthday) {
                continue;
            }
            Person p;
            memset(&p, 0, sizeof(p));
            snprintf(p.id, sizeof(p.id), "%s", id);
            snprintf(p.name, sizeof(p.name), "%s", name);
            snprintf(p.surname, sizeof(p.surname), "%s", surname);
            snprintf(p.birthday, sizeof(p.birthday), "%s", birthday);
            p.age_days = person_age_days(p.birthday);
            vector_add(v, &p);
        } else if (!strcmp(cmd, "remove")) {
            char *id = strtok(NULL, " \t\r\n");
            if (id) {
                vector_remove(v, id);
            }
        }
    }
    fclose(f);
    return 0;
}

static void fill_primes(int *a, int n) {
    int k = 0;
    for (int x = 2; k < n; x++) {
        int ok = 1;
        for (int d = 2; d * d <= x; d++) {
            if (x % d == 0) {
                ok = 0;
                break;
            }
        }
        if (ok) {
            a[k++] = x;
        }
    }
}

static void slot_add(void *p, size_t n) {
    for (int i = 0; i < SLOTS; i++) {
        if (!slots[i].used) {
            slots[i].p = p;
            slots[i].n = n;
            slots[i].used = 1;
            return;
        }
    }
}

static int slot_del(void *p) {
    for (int i = 0; i < SLOTS; i++) {
        if (slots[i].used && slots[i].p == p) {
            slots[i].used = 0;
            return 1;
        }
    }
    return 0;
}

static void free_slots(void) {
    for (int i = 0; i < SLOTS; i++) {
        if (slots[i].used) {
            allocator_block b = slots[i].p;
            allocator_free(mem, &b);
            slots[i].used = 0;
        }
    }
}

static int run_script(const char *size_s, const char *fit_s, const char *path) {
    size_t size = (size_t)strtoull(size_s, NULL, 10);
    allocator_fit_mode fit;
    if (parse_fit(fit_s, &fit) != 0) {
        printf("режим: first, best или worst\n");
        return 1;
    }
    if (allocator_init(NULL, &mem, NULL, NULL, size, fit) != 0) {
        printf("не удалось создать менеджер\n");
        return 1;
    }

    const char *text = "It works! ";
    char *str = NULL;
    int *primes = NULL;
    allocator_malloc(mem, strlen(text) + 1, (allocator_block *)&str);
    allocator_malloc(mem, 25 * sizeof(int), (allocator_block *)&primes);
    strcpy(str, text);
    fill_primes(primes, 25);

    vector_init(&list, mem);
    if (load_commands(&list, path) != 0) {
        return 1;
    }

    printf("данные:\n");
    vector_print(&list);
    printf("память:\n");
    allocator_dump(mem, dump_short);

    vector_free(&list);
    allocator_block b = primes;
    allocator_free(mem, &b);
    b = str;
    allocator_free(mem, &b);
    allocator_deinit(&mem);
    return 0;
}

static void help(void) {
    printf("alloc N | free OFFSET | list | dump | tags | fit first|best|worst\n");
    printf("file PATH | clear | help | quit\n");
}

static int run_cli(void) {
    allocator_init(NULL, &mem, NULL, NULL, 4096, ALLOCATOR_FIT_MODE_FIRST);
    memset(slots, 0, sizeof(slots));
    vector_init(&list, mem);
    printf("менеджер 4096 байт, режим first\n");
    help();

    char line[512];
    for (;;) {
        printf("> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }
        char *cmd = strtok(line, " \t\r\n");
        if (!cmd) {
            continue;
        }
        if (!strcmp(cmd, "quit") || !strcmp(cmd, "q")) {
            break;
        } else if (!strcmp(cmd, "help")) {
            help();
        } else if (!strcmp(cmd, "alloc")) {
            char *a = strtok(NULL, " \t\r\n");
            size_t n = a ? (size_t)strtoull(a, NULL, 10) : 0;
            void *p = NULL;
            if (allocator_malloc(mem, n, (allocator_block *)&p) != 0) {
                printf("нет свободного блока\n");
            } else {
                slot_add(p, n);
                printf("выделено: %p (%zu байт)\n",
                       (void *)((char *)p - (char *)allocator_base(mem)), n);
            }
        } else if (!strcmp(cmd, "free")) {
            char *a = strtok(NULL, " \t\r\n");
            size_t off = a ? (size_t)strtoull(a, NULL, 16) : 0;
            void *p = (char *)allocator_base(mem) + off;
            if (!slot_del(p)) {
                printf("такого блока нет\n");
            } else {
                allocator_block b = p;
                allocator_free(mem, &b);
                printf("освобождено: %p\n", (void *)off);
            }
        } else if (!strcmp(cmd, "list")) {
            for (int i = 0; i < SLOTS; i++) {
                if (slots[i].used) {
                    printf("%p %zu\n", (void *)((char *)slots[i].p - (char *)allocator_base(mem)),
                           slots[i].n);
                }
            }
        } else if (!strcmp(cmd, "dump")) {
            allocator_dump(mem, dump_full);
        } else if (!strcmp(cmd, "tags")) {
            allocator_tags_dump(mem);
        } else if (!strcmp(cmd, "fit")) {
            char *a = strtok(NULL, " \t\r\n");
            allocator_fit_mode m2;
            if (a && parse_fit(a, &m2) == 0) {
                allocator_set_fit_mode(mem, m2);
                printf("режим: %s\n", fit_name(m2));
            } else {
                printf("режим: first, best или worst\n");
            }
        } else if (!strcmp(cmd, "file")) {
            char *path = strtok(NULL, " \t\r\n");
            if (!path) {
                printf("нужен путь\n");
            } else {
                vector_free(&list);
                vector_init(&list, mem);
                if (load_commands(&list, path) == 0) {
                    vector_print(&list);
                }
            }
        } else if (!strcmp(cmd, "clear")) {
            free_slots();
            vector_free(&list);
            vector_init(&list, mem);
            printf("память освобождена\n");
        } else {
            printf("неизвестная команда\n");
        }
    }
    free_slots();
    vector_free(&list);
    allocator_deinit(&mem);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 4) {
        return run_script(argv[1], argv[2], argv[3]);
    }
    return run_cli();
}
