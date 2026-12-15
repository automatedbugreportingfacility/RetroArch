/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ra_trace_buffer.h"
#include <time.h>
#include <unistd.h>
#include <sched.h>
#include "../frontend/drivers/platform_unix.h"
#include "../version_git.h"

/* Bionic hides sched_getcpu() behind GNU feature-test macros. Griffin
 * has already included system headers; the public symbol exists on API 21. */
#if !defined(__USE_GNU)
extern int sched_getcpu(void);
#endif

static __thread int ra_trace_owner;
static ra_trace_buffer_t ra_trace_buf;
static bool ra_trace_recording;
static unsigned ra_trace_state = RA_TRACE_NO_CONTENT;
static uint64_t ra_trace_iteration;
static uint64_t ra_trace_stop_ns;
static uint32_t ra_trace_generation = 1;
static int ra_trace_timing_supported = -1;
static int ra_trace_timing_details = -1;
static uint64_t ra_trace_feedback_count;
static uint64_t ra_trace_latest_present_ns;
static uint64_t ra_trace_swap_dims, ra_trace_swap_mode;
static unsigned ra_trace_swap_transform, ra_trace_swap_current_transform, ra_trace_swap_images;
static bool ra_trace_swap_info_valid, ra_trace_swap_info_emitted;
static char ra_trace_start_metadata[1536];

static uint64_t ra_trace_clock_ns(void)
{
   struct timespec ts;
   if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
   return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}
bool ra_trace_active(void)
{
   /* Short circuit before touching main-thread-owned data. */
   return ra_trace_owner && ra_trace_recording;
}
void ra_trace_mark(unsigned event, uint64_t id, int64_t value)
{
   if (ra_trace_active())
   {
      if (event == RA_TRACE_TIMING_SUPPORT)
      {
         if (ra_trace_timing_supported == (int)value) return;
         ra_trace_timing_supported = (int)value;
      }
      if (event == RA_TRACE_TIMING_DETAILS)
      {
         if (ra_trace_timing_details == (int)value) return;
         ra_trace_timing_details = (int)value;
      }
      ra_trace_buffer_add(&ra_trace_buf, ra_trace_clock_ns(),
            ra_trace_iteration,event,ra_trace_state,id,value);
   }
}
void ra_trace_checkpoint(unsigned event)
{
   if (ra_trace_active())
   {
      struct timespec ts;
      uint64_t wall = ra_trace_clock_ns();
      int cpu = sched_getcpu();
      int64_t cpu_ns = -1;
      if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
         cpu_ns = (int64_t)ts.tv_sec * INT64_C(1000000000) + ts.tv_nsec;
      ra_trace_buffer_add(&ra_trace_buf, wall, ra_trace_iteration, event,
            ra_trace_state, cpu < 0 ? 0 : (uint64_t)cpu + 1, cpu_ns);
   }
}
void ra_trace_deadline(unsigned event, uint64_t id, int64_t absolute_us)
{
   if (ra_trace_active())
      ra_trace_mark(event, id, absolute_us * INT64_C(1000) - (int64_t)ra_trace_buf.start_ns);
}
void ra_trace_swapchain_info(uint64_t mode, uint64_t dims, unsigned transform,
      unsigned current_transform, unsigned images)
{
   /* Emit once per distinct configuration, including at capture start. */
   if (!ra_trace_owner) return;
   if (!ra_trace_swap_info_valid || mode != ra_trace_swap_mode
         || dims != ra_trace_swap_dims || transform != ra_trace_swap_transform
         || current_transform != ra_trace_swap_current_transform || images != ra_trace_swap_images)
   {
      ra_trace_swap_mode = mode;
      ra_trace_swap_dims = dims;
      ra_trace_swap_transform = transform;
      ra_trace_swap_current_transform = current_transform;
      ra_trace_swap_images = images;
      ra_trace_swap_info_valid = true;
      ra_trace_swap_info_emitted = false;
   }
   if (ra_trace_active() && !ra_trace_swap_info_emitted)
   {
      ra_trace_mark(RA_TRACE_SWAPCHAIN_INFO, mode, (int64_t)dims);
      ra_trace_mark(RA_TRACE_SWAPCHAIN_TRANSFORM,
            ((uint64_t)current_transform << 32) | transform, images);
      ra_trace_swap_info_emitted = true;
   }
}
void ra_trace_set_state(unsigned state)
{
   if (!ra_trace_owner || state == ra_trace_state) return;
   ra_trace_state=state;
   ra_trace_mark(RA_TRACE_STATE,0,state);
}
uint64_t ra_trace_present_id(uint32_t id)
{
   return ra_trace_active() ? ((uint64_t)ra_trace_generation << 32) | id : 0;
}
void ra_trace_swapchain_reset(void)
{
   if (ra_trace_active())
   {
      ra_trace_mark(RA_TRACE_SWAPCHAIN,ra_trace_generation,0);
      ++ra_trace_generation;
      ra_trace_timing_supported = -1;
      ra_trace_timing_details = -1;
      ra_trace_swap_info_emitted = false;
   }
}
void ra_trace_feedback(unsigned type, uint64_t id, uint64_t absolute_ns)
{
   if (ra_trace_active())
   {
      /* Zero desired time = ASAP, not a timestamp. Preserve that as -1. */
      int64_t relative = absolute_ns ? (int64_t)absolute_ns - (int64_t)ra_trace_buf.start_ns : -1;
      if (type == RA_TRACE_PRESENT_FEEDBACK && relative >= 0)
      {
         ++ra_trace_feedback_count;
         if (absolute_ns > ra_trace_latest_present_ns)
            ra_trace_latest_present_ns = absolute_ns;
      }
      ra_trace_mark(type,id,relative);
   }
}
static void ra_trace_notify(const char *msg)
{
   RARCH_LOG("[Diagnostic trace] %s\n", msg);
   runloop_msg_queue_push(msg, strlen(msg), 1, 180, false, NULL,
         MESSAGE_QUEUE_ICON_DEFAULT, MESSAGE_QUEUE_CATEGORY_INFO);
}
/* JNI method creates a private cache staging directory. Native CSV is closed
 * before Java's worker receives the directory. MediaStore publish is atomic
 * from the file picker's point of view (IS_PENDING). */
static bool ra_trace_export(void)
{
   JNIEnv *env = jni_thread_getenv();
   jclass cls;
   jmethodID create, publish;
   jstring jdir;
   const char *dir;
   char trace_path[PATH_MAX_LENGTH];
   char meta_path[PATH_MAX_LENGTH];
   FILE *fp;
   bool ok=false;
   bool meta_ok;
   int n1,n2;
   if (!env || !g_android || !g_android->activity) return false;
   cls=(*env)->GetObjectClass(env,g_android->activity->clazz);
   if (!cls) goto exception;
   create=(*env)->GetMethodID(env,cls,"createDiagnosticStaging","()Ljava/lang/String;");
   if (!create) goto out;
   publish=(*env)->GetMethodID(env,cls,"publishDiagnosticStaging","(Ljava/lang/String;)V");
   if (!publish) goto out;
   jdir=(jstring)(*env)->CallObjectMethod(env,g_android->activity->clazz,create);
   if ((*env)->ExceptionCheck(env) || !jdir) goto out;
   dir=(*env)->GetStringUTFChars(env,jdir,NULL);
   if (!dir) { (*env)->DeleteLocalRef(env,jdir); goto out; }
   n1=snprintf(trace_path,sizeof(trace_path),"%s/trace.csv",dir);
   n2=snprintf(meta_path,sizeof(meta_path),"%s/metadata.json",dir);
   (*env)->ReleaseStringUTFChars(env,jdir,dir);
   if (n1<0 || n2<0 || (size_t)n1>=sizeof(trace_path) || (size_t)n2>=sizeof(meta_path))
      goto out_dir;
   fp=fopen(trace_path,"wb");
   if (!fp) goto out_dir;
   ok=ra_trace_buffer_write(&ra_trace_buf,fp)!=0;
   if (fclose(fp)!=0) ok=false;
   if (!ok) goto out_dir;
   fp=fopen(meta_path,"wb");
   if (!fp) { ok=false; goto out_dir; }
   meta_ok=fprintf(fp,"{\n%s,\n\"records\":%" PRIu64 ",\n\"dropped_records\":%" PRIu64 ",\n\"duration_ns\":%" PRIu64 ",\n\"start_monotonic_ns\":%" PRIu64
         ",\n\"presentation_feedback_records\":%" PRIu64 ",\n\"last_display_timing_support\":%d\n}\n",
         ra_trace_start_metadata,(uint64_t)ra_trace_buf.count,ra_trace_buf.dropped,
         ra_trace_stop_ns-ra_trace_buf.start_ns,ra_trace_buf.start_ns,ra_trace_feedback_count,ra_trace_timing_supported)>=0;
   if (fclose(fp)!=0) meta_ok=false;
   ok=meta_ok;
   if (ok)
   {
      (*env)->CallVoidMethod(env,g_android->activity->clazz,publish,jdir);
      ok=!(*env)->ExceptionCheck(env);
   }
out_dir:
   (*env)->DeleteLocalRef(env,jdir);
out:
   (*env)->DeleteLocalRef(env,cls);
exception:
   if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok=false; }
   return ok;
}
void ra_trace_finish(void)
{
   if (!ra_trace_active()) return;
   ra_trace_mark(RA_TRACE_STOP,0,0);
   ra_trace_stop_ns=ra_trace_clock_ns();
   ra_trace_recording=false;
   /* Keep the buffer on synchronous staging failure; a later ON retries. */
   if (ra_trace_export())
   {
      ra_trace_buffer_free(&ra_trace_buf);
      ra_trace_notify("Diagnostic trace export queued");
   }
   else
      ra_trace_notify("Diagnostic trace staging failed; trace kept in RAM");
}
void ra_trace_control(bool *enable, bool threaded)
{
   settings_t *s = config_get_ptr();
   video_driver_state_t *v = video_state_get_ptr();
   const char *vid;
   const char *aud;
   struct timespec boot_ts;
   int64_t boot_ns = -1;
   if (!ra_trace_owner) *enable=false; /* Never resume a saved recording at startup. */
   ra_trace_owner=1;
   if (ra_trace_recording) ++ra_trace_iteration;
   if (threaded && *enable)
   {
      *enable=false;
      ra_trace_notify("Diagnostic trace requires Threaded Video Pipeline OFF");
   }
   if (ra_trace_recording && (!*enable || ra_trace_buf.count >= ra_trace_buf.capacity-64))
   {
      *enable=false;
      ra_trace_finish();
      return;
   }
   if (!*enable || ra_trace_recording) return;
   if (ra_trace_buf.records)
   {
      /* Previous synchronous staging failure: retry before accepting a new capture. */
      if (!ra_trace_export())
      {
         *enable=false;
         ra_trace_notify("Previous diagnostic trace could not be exported");
         return;
      }
      ra_trace_buffer_free(&ra_trace_buf);
      *enable=false;
      ra_trace_notify("Previous diagnostic trace export queued; toggle ON again to record");
      return;
   }
   if (!ra_trace_buffer_init(&ra_trace_buf,RA_TRACE_CAPACITY,ra_trace_clock_ns()))
   {
      *enable=false;
      ra_trace_notify("Cannot allocate diagnostic trace buffer");
      return;
   }
   /* Start time after prefault; no synthetic allocation interval in trace. */
   ra_trace_buf.start_ns=ra_trace_clock_ns();
#ifdef CLOCK_BOOTTIME
   if (clock_gettime(CLOCK_BOOTTIME, &boot_ts) == 0)
      boot_ns = (int64_t)boot_ts.tv_sec * INT64_C(1000000000) + boot_ts.tv_nsec;
#endif
   ra_trace_iteration=0;
   ra_trace_generation=1;
   ra_trace_timing_supported=-1;
   ra_trace_timing_details=-1;
   ra_trace_swap_info_emitted=false;
   ra_trace_feedback_count=0;
   ra_trace_latest_present_ns=0;
   vid=video_driver_get_ident();
   aud=audio_driver_get_ident();
   /* Driver identifiers are internal, fixed strings, not user paths. */
   snprintf(ra_trace_start_metadata,sizeof(ra_trace_start_metadata),
      "\"schema\":2,\n\"base_commit\":\"493eec70e85c48d06cea7825edbb5b02dc0dbf5a\",\n"
      "\"diagnostic_revision\":\"diag-v2\",\n\"build_git_version\":\"%s\",\n\"clock\":\"CLOCK_MONOTONIC, relative ns\",\n"
      "\"core_fps\":%.9g,\n\"core_sample_rate\":%.9g,\n\"configured_display_hz\":%.9g,\n"
      "\"video_driver\":\"%s\",\n\"audio_driver\":\"%s\",\n"
      "\"vsync\":%d,\n\"audio_sync\":%d,\n\"exact_content_rate\":%d,\n"
      "\"gated_sampling\":%d,\n\"display_sampling\":%d,\n\"swap_interval\":%u,\n\"frame_delay\":%u,\n\"auto_frame_delay\":%d,\n\"threaded_video\":0,\n\"start_boottime_ns\":%" PRId64 ",\n\"runloop_tid\":%d,\n\"process_pid\":%d",
#ifdef HAVE_GIT_VERSION
      retroarch_git_version,
#else
      "unavailable",
#endif
      v->av_info.timing.fps,v->av_info.timing.sample_rate,(double)s->floats.video_refresh_rate,
      vid?vid:"unknown",aud?aud:"unknown",s->bools.video_vsync,s->bools.audio_sync,
      s->bools.vrr_runloop_enable,s->bools.video_frame_time_sample_gated,
      s->bools.video_frame_time_sample_from_display,s->uints.video_swap_interval,
      s->uints.video_frame_delay,s->bools.video_frame_delay_auto,boot_ns,(int)gettid(),(int)getpid());
   ra_trace_recording=true;
   ra_trace_mark(RA_TRACE_STATE,0,ra_trace_state);
   ra_trace_notify("Diagnostic trace recording");
}
