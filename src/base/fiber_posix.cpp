#if defined(__APPLE__) && !defined(_XOPEN_SOURCE)
// Darwin exposes ucontext only with a feature level set before <ucontext.h>.
#define _XOPEN_SOURCE 700
#endif

#include <rex/platform.h>
#if REX_PLATFORM_LINUX || REX_PLATFORM_MAC

#include <rex/platform/thread.h>

#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // Darwin deprecates the ucontext API
#endif

#include <cassert>
#include <memory>

namespace rex::platform {

namespace {
thread_local Fiber* g_current_fiber = nullptr;
}  // namespace

#if REX_PLATFORM_ANDROID
// LOCAL (lms-recomp): bionic lacks getcontext/makecontext/swapcontext. Minimal stack switch:
// push callee-saved x19-x30 and d8-d15 (160 bytes), store sp to *from_sp, load sp from to_sp,
// pop and return. A new fiber stack starts with a frame whose x30 is the entry thunk.
extern "C" void rex_fiber_switch(void** from_sp, void* to_sp);
extern "C" void rex_fiber_entry_thunk();
#if defined(__aarch64__)
asm(R"(
.text
.global rex_fiber_switch
.type rex_fiber_switch, %function
rex_fiber_switch:
  sub sp, sp, #160
  stp x19, x20, [sp, #0]
  stp x21, x22, [sp, #16]
  stp x23, x24, [sp, #32]
  stp x25, x26, [sp, #48]
  stp x27, x28, [sp, #64]
  stp x29, x30, [sp, #80]
  stp d8, d9, [sp, #96]
  stp d10, d11, [sp, #112]
  stp d12, d13, [sp, #128]
  stp d14, d15, [sp, #144]
  mov x2, sp
  str x2, [x0]
  mov sp, x1
  ldp x19, x20, [sp, #0]
  ldp x21, x22, [sp, #16]
  ldp x23, x24, [sp, #32]
  ldp x25, x26, [sp, #48]
  ldp x27, x28, [sp, #64]
  ldp x29, x30, [sp, #80]
  ldp d8, d9, [sp, #96]
  ldp d10, d11, [sp, #112]
  ldp d12, d13, [sp, #128]
  ldp d14, d15, [sp, #144]
  add sp, sp, #160
  ret
.size rex_fiber_switch, .-rex_fiber_switch
.global rex_fiber_entry_thunk
.type rex_fiber_entry_thunk, %function
rex_fiber_entry_thunk:
  mov x29, #0
  bl rex_fiber_trampoline_c
  brk #0
.size rex_fiber_entry_thunk, .-rex_fiber_entry_thunk
)");
#elif defined(__x86_64__)
asm(R"(
.text
.global rex_fiber_switch
.type rex_fiber_switch, @function
rex_fiber_switch:
  pushq %rbp
  pushq %rbx
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  subq $8, %rsp
  stmxcsr (%rsp)
  fnstcw 4(%rsp)
  movq %rsp, (%rdi)
  movq %rsi, %rsp
  ldmxcsr (%rsp)
  fldcw 4(%rsp)
  addq $8, %rsp
  popq %r15
  popq %r14
  popq %r13
  popq %r12
  popq %rbx
  popq %rbp
  ret
.size rex_fiber_switch, .-rex_fiber_switch
.global rex_fiber_entry_thunk
.type rex_fiber_entry_thunk, @function
rex_fiber_entry_thunk:
  subq $8, %rsp
  call rex_fiber_trampoline_c
  ud2
.size rex_fiber_entry_thunk, .-rex_fiber_entry_thunk
)");
#endif
extern "C" void rex_fiber_trampoline_c();
#endif

Fiber* Fiber::GetCurrent() {
  return g_current_fiber;
}

Fiber* Fiber::ConvertCurrentThread() {
  auto f = std::make_unique<Fiber>();
#if !REX_PLATFORM_ANDROID
  if (getcontext(&f->context_) == -1) {
    return nullptr;
  }
#endif
  f->is_thread_fiber_ = true;
  g_current_fiber = f.get();
  return f.release();
}

Fiber* Fiber::Create(size_t stack_size, void (*entry)(void*), void* arg) {
  auto f = std::make_unique<Fiber>();
  f->entry_ = entry;
  f->arg_ = arg;
  f->stack_.resize(stack_size);

#if REX_PLATFORM_ANDROID
  {
    uintptr_t top = reinterpret_cast<uintptr_t>(f->stack_.data() + f->stack_.size()) & ~uintptr_t(15);
#if defined(__aarch64__)
    top -= 160;
    void** frame = reinterpret_cast<void**>(top);
    for (int i = 0; i < 20; ++i) frame[i] = nullptr;
    frame[11] = reinterpret_cast<void*>(&rex_fiber_entry_thunk);  // x30 slot at [sp, #88]
#else
    top -= 8;  // return address slot
    *reinterpret_cast<void**>(top) = reinterpret_cast<void*>(&rex_fiber_entry_thunk);
    top -= 6 * 8 + 8;
    u32* csr = reinterpret_cast<u32*>(top);
    csr[0] = 0x1F80;  // default MXCSR
    csr[1] = 0x037F;  // default x87 control word
    for (int i = 1; i < 7; ++i) reinterpret_cast<u64*>(top)[i] = 0;
#endif
    f->saved_sp_ = reinterpret_cast<void*>(top);
  }
  return f.release();
#else
  if (getcontext(&f->context_) == -1) {
    return nullptr;
  }
  f->context_.uc_stack.ss_sp = f->stack_.data();
  f->context_.uc_stack.ss_size = f->stack_.size();
  f->context_.uc_link = nullptr;
  makecontext(&f->context_, &Fiber::Trampoline, 0);
  return f.release();
#endif
}

/*static*/ void Fiber::Trampoline() {
  Fiber* f = g_current_fiber;
  f->entry_(f->arg_);
}

void Fiber::SwitchTo(Fiber* target) {
  Fiber* from = g_current_fiber;
  g_current_fiber = target;
#if REX_PLATFORM_ANDROID
  rex_fiber_switch(&from->saved_sp_, target->saved_sp_);
#else
  swapcontext(&from->context_, &target->context_);
#endif
}

void Fiber::Destroy() {
  if (is_thread_fiber_) {
    if (g_current_fiber == this) {
      g_current_fiber = nullptr;
    }
  } else {
    assert(this != g_current_fiber && "Destroy called on the currently running fiber");
  }
  delete this;
}

}  // namespace rex::platform

#if REX_PLATFORM_ANDROID
extern "C" void rex_fiber_trampoline_c() {
  rex::platform::Fiber::RunTrampoline();
}
#endif

#endif  // REX_PLATFORM_LINUX || REX_PLATFORM_MAC
