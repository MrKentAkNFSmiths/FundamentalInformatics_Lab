#ifndef VECTOR_H
#define VECTOR_H

#include "allocator.h"

#include <stddef.h>

typedef struct Person {
    char id[16];
    char name[16];
    char surname[24];
    char birthday[16];
    int age_days;
} Person;

typedef struct Vector {
    Person *buffer;
    size_t capacity; /* сколько элементов влезает */
    size_t size;     /* сколько занято */
    allocator_context mem;
} Vector;

int vector_init(Vector *v, allocator_context mem);
int vector_add(Vector *v, const Person *p);
int vector_remove(Vector *v, const char *id);
void vector_print(const Vector *v);
void vector_free(Vector *v);

int person_age_days(const char *birthday);

#endif
