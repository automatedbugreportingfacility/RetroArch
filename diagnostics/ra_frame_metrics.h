/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RA_FRAME_METRICS_H
#define RA_FRAME_METRICS_H
#include <stdint.h>
#include <retro_inline.h>
#include <stddef.h>
#include <stdlib.h>
#include <math.h>

/* A baseline is valid only between consecutive eligible callbacks of the
 * same timing source. No duration-based outlier rejection. */
static INLINE int ra_frame_interval_accept(int *baseline_valid,
      int eligible, int same_source, int64_t interval_us)
{
   int accepted = *baseline_valid && eligible && same_source && interval_us > 0;
   *baseline_valid = eligible;
   return accepted;
}

/* Core-start ring, independent of the callback/display estimator. */
#define RA_CORE_INTERVAL_CAPACITY 2048u
typedef struct ra_core_intervals {
   int64_t samples[RA_CORE_INTERVAL_CAPACITY];
   int64_t last_us;
   unsigned count, next;
   int baseline_valid;
} ra_core_intervals_t;
static INLINE void ra_core_interval_push(ra_core_intervals_t *r, int eligible, int64_t now)
{
   int64_t interval = now - r->last_us;
   if (ra_frame_interval_accept(&r->baseline_valid, eligible, 1, interval))
   {
      r->samples[r->next] = interval;
      r->next = (r->next + 1) % RA_CORE_INTERVAL_CAPACITY;
      if (r->count < RA_CORE_INTERVAL_CAPACITY) ++r->count;
   }
   r->last_us = now;
}

typedef struct ra_frame_metrics
{
   unsigned count;
   double mean, sd, min, p50, p95, p99, max;
} ra_frame_metrics_t;

static INLINE int ra_frame_compare(const void *a, const void *b)
{
   int64_t x = *(const int64_t*)a, y = *(const int64_t*)b;
   return (x > y) - (x < y);
}

/* Microsecond units; sample standard deviation, nearest-rank percentiles.
 * scratch is a caller-owned buffer of n elements, NULL for mean/SD only. */
static INLINE ra_frame_metrics_t ra_frame_measure(const int64_t *samples,
      unsigned n, int64_t *scratch)
{
   ra_frame_metrics_t m = {0, 0, 0, 0, 0, 0, 0, 0};
   unsigned i;
   double m2 = 0;
   m.count = n;
   for (i = 0; i < n; i++)
   {
      double x = (double)samples[i];
      double delta = x - m.mean;
      m.mean += delta / (i + 1);
      m2 += delta * (x - m.mean);
      if (!i || x < m.min) m.min = x;
      if (!i || x > m.max) m.max = x;
      if (scratch) scratch[i] = samples[i];
   }
   if (n > 1 && m2 > 0) m.sd = sqrt(m2 / (n - 1));
   if (n && scratch)
   {
      qsort(scratch, n, sizeof(*scratch), ra_frame_compare);
      m.p50 = (double)scratch[(n * 50u + 99u) / 100u - 1];
      m.p95 = (double)scratch[(n * 95u + 99u) / 100u - 1];
      m.p99 = (double)scratch[(n * 99u + 99u) / 100u - 1];
   }
   return m;
}
#endif
