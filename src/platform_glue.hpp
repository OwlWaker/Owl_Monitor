// platform_glue.hpp - Objective-C 运行时桥：经运行时的 C 接口访问 Cocoa 窗口、视图与图层，
// 使其余实现单元保持纯 C++；实现都在 platform_glue.cpp，由 visual_ui_internal.hpp 收拢，不随安装外传
#pragma once

// 桥与自动释放池声明用到的 Cocoa / CoreGraphics 类型
#include <CoreGraphics/CGGeometry.h>
#include <objc/NSObjCRuntime.h>
#include <objc/objc.h>

namespace vu
{

namespace detail
{

// 选择器都是字符串，编译期不做检查，写错了只在运行期表现为消息没人应答
id ObjcClass(const char* name);
id ObjcAllocInit(const char* name);
id MsgSendId(id receiver, const char* selector);
void MsgSendIdArg(id receiver, const char* selector, id value);
void MsgSendBoolArg(id receiver, const char* selector, BOOL value);
void MsgSendUIntArg(id receiver, const char* selector, NSUInteger value);
void MsgSendScaleArg(id receiver, const char* selector, CGFloat value);
void MsgSendSizeArg(id receiver, const char* selector, CGSize value);
CGFloat MsgSendScale(id receiver, const char* selector);

// 纯 C++ 用不了 @autoreleasepool，改用 NSAutoreleasePool：alloc + init 压入、drain 弹出；
// 没有池时运行时会抱怨对象在没有池的情况下被自动释放
class AutoreleasePool
{
  public:
    AutoreleasePool();
    ~AutoreleasePool();

    AutoreleasePool(const AutoreleasePool&) = delete;
    AutoreleasePool& operator=(const AutoreleasePool&) = delete;

  private:
    id pool_ = nil;
};
} // namespace detail

} // namespace vu
