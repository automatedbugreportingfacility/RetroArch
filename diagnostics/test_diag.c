/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ra_frame_metrics.h"
#include "ra_trace_buffer.h"
#include "ra_trace.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
   int baseline = 0;
   int64_t samples[2048], scratch[2048];
   ra_frame_metrics_t m;
   unsigned i;
   ra_trace_buffer_t trace = {0, 0, 0, 0, 0};
   FILE *f;
   char line[256];

   assert(RA_TRACE_HUD_END == 29 && RA_TRACE_ITER_BEGIN == 30
         && RA_TRACE_SLEEP_PLAN == 46 && RA_TRACE_TIMING_DETAILS == 61);

   /* 50 FPS samples survive the 120 Hz mismatch, including short/long stalls. */
   assert(!ra_frame_interval_accept(&baseline, 1, 1, 20000));
   assert(ra_frame_interval_accept(&baseline, 1, 1, 20000));
   assert(ra_frame_interval_accept(&baseline, 1, 1, 100000));
   assert(ra_frame_interval_accept(&baseline, 1, 1, 1000));
   /* Menu/pause: no gap across a transition, even without intervening callbacks. */
   assert(!ra_frame_interval_accept(&baseline, 0, 1, 5000000));
   assert(!ra_frame_interval_accept(&baseline, 1, 1, 5000000));
   assert(ra_frame_interval_accept(&baseline, 1, 1, 20000));
   baseline=0;
   assert(!ra_frame_interval_accept(&baseline, 1, 1, 4000000));
   assert(ra_frame_interval_accept(&baseline, 1, 1, 20000));
   assert(!ra_frame_interval_accept(&baseline, 1, 0, 20000));
   assert(!ra_frame_interval_accept(&baseline, 1, 1, 0));
   for (i=0;i<2048;i++) samples[i]=20000;
   m=ra_frame_measure(samples,2048,scratch);
   assert(m.mean==20000 && m.sd==0 && m.p99==20000);
   samples[1024]=100000;
   m=ra_frame_measure(samples,2048,scratch);
   assert(fabs(m.mean-20039.0625)<1e-8);
   assert(fabs(m.sd-80000.0/sqrt(2048.0))<1e-7);
   assert(m.min==20000 && m.max==100000 && m.p50==20000 && m.p99==20000);
   samples[0]=INT64_C(9000000000); /* no integer overflow */
   m=ra_frame_measure(samples,2048,scratch);
   assert(isfinite(m.sd) && m.max==9000000000.0);
   m=ra_frame_measure(samples,0,scratch);
   assert(m.count==0 && m.mean==0 && m.sd==0);

   {
      ra_core_intervals_t r = { {0}, 0, 0, 0, 0 };
      ra_core_interval_push(&r, 1, 1000);
      ra_core_interval_push(&r, 1, 21000);
      ra_core_interval_push(&r, 1, 121000);
      ra_core_interval_push(&r, 1, 122000);
      ra_core_interval_push(&r, 0, 600000);
      ra_core_interval_push(&r, 1, 800000);
      ra_core_interval_push(&r, 1, 820000);
      assert(r.count==4 && r.samples[0]==20000 && r.samples[1]==100000
            && r.samples[2]==1000 && r.samples[3]==20000);
      for (i=0;i<4096;i++) ra_core_interval_push(&r,1,840000+20000*(int64_t)i);
      assert(r.count==RA_CORE_INTERVAL_CAPACITY);
      m=ra_frame_measure(r.samples,r.count,NULL);
      assert(m.mean==20000 && m.sd==0);
   }
   assert(ra_trace_buffer_init(&trace,2,1000));
   assert(!ra_trace_buffer_init(&trace,2,1000));
   ra_trace_buffer_add(&trace,1000,1,1,0,123,456);
   ra_trace_buffer_add(&trace,2000,2,16,0,123,-500);
   ra_trace_buffer_add(&trace,3000,3,1,0,0,0);
   assert(trace.count==2 && trace.dropped==1);
   assert(trace.records[1].time_ns==1000 && trace.records[1].value==-500);
   f=tmpfile(); assert(f && ra_trace_buffer_write(&trace,f));
   rewind(f);
   assert(fgets(line,sizeof(line),f) && !strcmp(line,"time_ns,iteration,event,state,id,value\n"));
   assert(fgets(line,sizeof(line),f) && !strcmp(line,"0,1,1,0,123,456\n"));
   assert(fgets(line,sizeof(line),f) && !strcmp(line,"1000,2,16,0,123,-500\n"));
   assert(!fgets(line,sizeof(line),f));
   fclose(f);
   ra_trace_buffer_free(&trace);
   assert(!trace.records && !trace.count && !trace.dropped);
   puts("Diagnostic metrics and trace tests passed.");
   return 0;
}
