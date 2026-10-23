#pragma once

#include <CoreFoundation/CoreFoundation.h>

// CoreFoundation 对象的 RAII 所有者：Adopt（接管 +1 引用）或默认构造，析构时 CFRelease。
// 只用于 .mm 的 Cocoa 查询；与 Obj-C 的引用计数分开管理。
// RAII owner for CoreFoundation objects: adopts a +1 reference and CFReleases it on
// destruction. Kept for the .mm query units; Objective-C lifetimes stay separate.
class CFRef
{
  public:
    explicit CFRef(CFTypeRef ref = nullptr) : ref_(ref) {}
    ~CFRef()
    {
        Reset();
    }

    CFRef(const CFRef&) = delete;
    CFRef& operator=(const CFRef&) = delete;

    CFRef(CFRef&& other) noexcept : ref_(other.Release()) {}
    CFRef& operator=(CFRef&& other) noexcept
    {
        if (this != &other)
        {
            Reset();
            ref_ = other.Release();
        }
        return *this;
    }

    CFTypeRef Get() const
    {
        return ref_;
    }

    CFTypeRef Release()
    {
        CFTypeRef ref = ref_;
        ref_ = nullptr;
        return ref;
    }

    void Reset(CFTypeRef ref = nullptr)
    {
        if (ref_)
            CFRelease(ref_);
        ref_ = ref;
    }

  private:
    CFTypeRef ref_ = nullptr;
};
