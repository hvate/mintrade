/*
 * 2026 Hvate
 * All rights reserved.
 *
 * closure_t 实现 — 分配 ffi 闭包并按参数类型准备调用接口，失败时抛 std::bad_alloc。
 */

#include "closure_t.h"

using namespace ploutus::utils;

closure_t::closure_t(ffi_type* rett, std::initializer_list<ffi_type*> argts, void (*fun)(ffi_cif *cif, void* ret, void** args, void* user_data), void* user)
  : raw_(nullptr),
    argts_(argts),
    closure_(static_cast<ffi_closure*>(ffi_closure_alloc(sizeof(ffi_closure), &raw_)), [](ffi_closure *c){ ffi_closure_free(c); })
{
    auto res = ffi_prep_cif(&cif_, FFI_DEFAULT_ABI, argts_.size(), rett, argts_.data());
    if (res != FFI_OK) throw std::bad_alloc();

    res = ffi_prep_closure_loc(closure_.get(), &cif_, fun, user, raw_);
    if (res != FFI_OK) throw std::bad_alloc();
}
