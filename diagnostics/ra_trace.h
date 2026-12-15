/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RA_TRACE_H
#define RA_TRACE_H
#include <stdint.h>
#include <boolean.h>

enum ra_trace_event_type {
   RA_TRACE_STATE=1, RA_TRACE_CORE_BEGIN, RA_TRACE_CORE_END,
   RA_TRACE_CALLBACK, RA_TRACE_SAMPLE, RA_TRACE_RENDER_BEGIN,
   RA_TRACE_RENDER_END, RA_TRACE_TIMER_BEGIN, RA_TRACE_TIMER_END,
   RA_TRACE_ACQUIRE_BEGIN, RA_TRACE_ACQUIRE_END, RA_TRACE_SUBMIT_BEGIN,
   RA_TRACE_SUBMIT_END, RA_TRACE_PRESENT_BEGIN, RA_TRACE_PRESENT_END,
   RA_TRACE_PRESENT_FEEDBACK, RA_TRACE_PRESENT_EARLIEST,
   RA_TRACE_PRESENT_DESIRED, RA_TRACE_PRESENT_MARGIN,
   RA_TRACE_SWAPCHAIN, RA_TRACE_TIMING_SUPPORT, RA_TRACE_QUERY_BEGIN,
   RA_TRACE_QUERY_END, RA_TRACE_FENCE_BEGIN, RA_TRACE_FENCE_END,
   RA_TRACE_BOUNDARY, RA_TRACE_STOP, RA_TRACE_HUD_BEGIN, RA_TRACE_HUD_END,
   /* v2: retain all v1 IDs. Checkpoints carry thread CPU time and CPU index. */
   RA_TRACE_ITER_BEGIN, RA_TRACE_ITER_END, RA_TRACE_TASK_BEGIN, RA_TRACE_TASK_END,
   RA_TRACE_COMPANION_BEGIN, RA_TRACE_COMPANION_END,
   RA_TRACE_PRE_ANDROID, RA_TRACE_POST_ANDROID, RA_TRACE_STATE_CHECK_BEGIN,
   RA_TRACE_STATE_CHECK_END, RA_TRACE_AUTOSAVE_LOCK_BEGIN, RA_TRACE_AUTOSAVE_LOCK_END,
   RA_TRACE_INPUT_BEGIN, RA_TRACE_INPUT_END, RA_TRACE_LOOPER_BEGIN, RA_TRACE_LOOPER_END,
   RA_TRACE_SLEEP_PLAN, RA_TRACE_SLEEP_BEGIN, RA_TRACE_SLEEP_END,
   RA_TRACE_SLEEP_RESULT, RA_TRACE_SPIN_BEGIN, RA_TRACE_SPIN_END,
   RA_TRACE_CORE_CPU_BEGIN, RA_TRACE_CORE_CPU_END, RA_TRACE_PACE_BEGIN,
   RA_TRACE_SWAPCHAIN_INFO, RA_TRACE_SWAPCHAIN_TRANSFORM,
   RA_TRACE_UPLOAD_SUBMIT_BEGIN, RA_TRACE_UPLOAD_SUBMIT_END,
   RA_TRACE_QUEUE_LOCK_BEGIN, RA_TRACE_QUEUE_LOCK_END, RA_TRACE_TIMING_DETAILS
};
enum ra_trace_state_bits {
   RA_TRACE_MENU=1, RA_TRACE_PAUSED=2, RA_TRACE_FAST=4,
   RA_TRACE_IDLE=8, RA_TRACE_NO_CONTENT=16, RA_TRACE_SLOW=32,
   RA_TRACE_OTHER=64
};
#ifdef ANDROID
/* These functions are inert off the owning runloop thread. */
void ra_trace_control(bool *enable, bool threaded);
void ra_trace_set_state(unsigned state);
void ra_trace_mark(unsigned type, uint64_t id, int64_t value);
bool ra_trace_active(void);
/* Sample wall/CPU time and CPU number at a phase boundary. */
void ra_trace_checkpoint(unsigned event);
void ra_trace_deadline(unsigned event, uint64_t id, int64_t absolute_us);
void ra_trace_swapchain_info(uint64_t mode, uint64_t dims, unsigned transform,
      unsigned current_transform, unsigned images);
uint64_t ra_trace_present_id(uint32_t id);
void ra_trace_swapchain_reset(void);
void ra_trace_feedback(unsigned type, uint64_t id, uint64_t absolute_ns);
void ra_trace_finish(void);
#else
#define ra_trace_control(enable, threaded) ((void)0)
#define ra_trace_set_state(state) ((void)0)
#define ra_trace_mark(type, id, value) ((void)0)
#define ra_trace_active() (false)
#define ra_trace_checkpoint(event) ((void)0)
#define ra_trace_deadline(event, id, absolute_us) ((void)0)
#define ra_trace_swapchain_info(mode, dims, transform, current_transform, images) ((void)0)
#define ra_trace_present_id(id) (0)
#define ra_trace_swapchain_reset() ((void)0)
#define ra_trace_feedback(type, id, absolute_ns) ((void)0)
#define ra_trace_finish() ((void)0)
#endif
#endif
