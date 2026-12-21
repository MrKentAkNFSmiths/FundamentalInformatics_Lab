#include "vector.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}

int person_age_days(const char *birthday) {
    int d = 0, m = 0, y = 0;
    if (sscanf(birthday, "%d.%d.%d", &d, &m, &y) != 3) {
        return 0;
    }
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int today = days_from_civil(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
    int born = days_from_civil(y, m, d);
    return today - born;
}

int vector_init(Vector *v, allocator_context mem) {
    if (!v || !mem) {
        return -1;
    }
    v->buffer = NULL;
    v->capacity = 0;
    v->size = 0;
    v->mem = mem;
    return 0;
}

static int reserve(Vector *v, size_t need) {
    if (need <= v->capacity) {
        return 0;
    }
    size_t cap = v->capacity ? v->capacity * 2 : 4;
    while (cap < need) {
        cap *= 2;
    }
    allocator_block nb = NULL;
    if (allocator_malloc(v->mem, cap * sizeof(Person), &nb) != 0) {
        return -1;
    }
    Person *np = (Person *)nb;
    if (v->size) {
        memcpy(np, v->buffer, v->size * sizeof(Person));
    }
    if (v->buffer) {
        allocator_block old = v->buffer;
        allocator_free(v->mem, &old);
    }
    v->buffer = np;
    v->capacity = cap;
    return 0;
}

int vector_add(Vector *v, const Person *p) {
    if (!v || !p) {
        return -1;
    }
    if (reserve(v, v->size + 1) != 0) {
        return -1;
    }
    size_t pos = 0;
    while (pos < v->size && v->buffer[pos].age_days >= p->age_days) {
        pos++;
    }
    for (size_t i = v->size; i > pos; i--) {
        v->buffer[i] = v->buffer[i - 1];
    }
    v->buffer[pos] = *p;
    v->size++;
    return 0;
}

static int same_id(const char *a, const char *b) {
    char *ea = NULL, *eb = NULL;
    unsigned long long x = strtoull(a, &ea, 10);
    unsigned long long y = strtoull(b, &eb, 10);
    if (ea && eb && *ea == '\0' && *eb == '\0') {
        return x == y;
    }
    return strcmp(a, b) == 0;
}

int vector_remove(Vector *v, const char *id) {
    if (!v || !id) {
        return -1;
    }
    size_t w = 0;
    for (size_t i = 0; i < v->size; i++) {
        if (!same_id(v->buffer[i].id, id)) {
            v->buffer[w++] = v->buffer[i];
        }
    }
    v->size = w;
    return 0;
}

void vector_print(const Vector *v) {
    for (size_t i = 0; i < v->size; i++) {
        const Person *p = &v->buffer[i];
        printf("%s %s %s %s\n", p->id, p->name, p->surname, p->birthday);
    }
}

void vector_free(Vector *v) {
    if (v->buffer) {
        allocator_block b = v->buffer;
        allocator_free(v->mem, &b);
    }
    v->buffer = NULL;
    v->size = 0;
    v->capacity = 0;
}
