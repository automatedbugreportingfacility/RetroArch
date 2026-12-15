/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RA_TRACE_BUFFER_H
#define RA_TRACE_BUFFER_H
#include <stdint.h>
#include <retro_inline.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <string.h>
#define RA_TRACE_CAPACITY 1048576u

typedef struct ra_trace_record {
   uint64_t time_ns, iteration, id;
   int64_t value;
   unsigned event, state;
} ra_trace_record_t;
typedef struct ra_trace_buffer {
   ra_trace_record_t *records;
   size_t count, capacity;
   uint64_t dropped, start_ns;
} ra_trace_buffer_t;

static INLINE int ra_trace_buffer_init(ra_trace_buffer_t *b, size_t capacity,
      uint64_t now)
{
   size_t i, bytes;
   volatile unsigned char *touch;
   if (b->records || !capacity || capacity > SIZE_MAX / sizeof(*b->records))
      return 0;
   b->records = (ra_trace_record_t*)calloc(capacity, sizeof(*b->records));
   if (!b->records) return 0;
   bytes = capacity * sizeof(*b->records);
   touch = (volatile unsigned char*)b->records;
   /* Fault in all pages before the first gameplay callback. */
   for (i=0; i<bytes; i+=4096) touch[i]=0;
   touch[bytes-1]=0;
   b->count=0; b->capacity=capacity; b->dropped=0; b->start_ns=now;
   return 1;
}
static INLINE void ra_trace_buffer_add(ra_trace_buffer_t *b, uint64_t now,
      uint64_t iteration, unsigned event, unsigned state, uint64_t id,
      int64_t value)
{
   ra_trace_record_t *r;
   if (!b->records) return;
   if (now < b->start_ns || b->count >= b->capacity)
   { b->dropped++; return; }
   r=&b->records[b->count++];
   r->time_ns=now-b->start_ns; r->iteration=iteration; r->event=event;
   r->state=state; r->id=id; r->value=value;
}
static INLINE int ra_trace_buffer_write(const ra_trace_buffer_t *b, FILE *out)
{
   size_t i;
   if (!out || fprintf(out,"time_ns,iteration,event,state,id,value\n") < 0)
      return 0;
   for (i=0; i<b->count; i++)
   {
      const ra_trace_record_t *r=&b->records[i];
      if (fprintf(out,"%" PRIu64 ",%" PRIu64 ",%u,%u,%" PRIu64 ",%" PRId64 "\n",
            r->time_ns,r->iteration,r->event,r->state,r->id,r->value)<0)
         return 0;
   }
   return fflush(out)==0 && !ferror(out);
}
static INLINE void ra_trace_buffer_free(ra_trace_buffer_t *b)
{
   free(b->records); memset(b,0,sizeof(*b));
}
#endif
