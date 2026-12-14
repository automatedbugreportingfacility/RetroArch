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
   RA_TRACE_BOUNDARY, RA_TRACE_STOP, RA_TRACE_HUD_BEGIN, RA_TRACE_HUD_END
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
uint64_t ra_trace_present_id(uint32_t id);
void ra_trace_swapchain_reset(void);
void ra_trace_feedback(unsigned type, uint64_t id, uint64_t absolute_ns);
void ra_trace_finish(void);
#else
#define ra_trace_control(enable, threaded) ((void)0)
#define ra_trace_set_state(state) ((void)0)
#define ra_trace_mark(type, id, value) ((void)0)
#define ra_trace_active() (false)
#define ra_trace_present_id(id) (0)
#define ra_trace_swapchain_reset() ((void)0)
#define ra_trace_feedback(type, id, absolute_ns) ((void)0)
#define ra_trace_finish() ((void)0)
#endif
#endif
