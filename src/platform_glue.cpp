// platform_glue.cpp - Objective-C 运行时桥：经运行时的 C 接口访问 Cocoa 的窗口、视图与图层，
// 使其余实现单元保持纯 C++
#include "platform_glue.hpp"

#include <objc/message.h>
#include <objc/runtime.h>

namespace vu
{
namespace detail
{
// 选择器都是字符串，编译期不做检查，写错了只在运行期表现为消息没人应答

// 取一个类对象，没有这个类时为 nil
id ObjcClass(const char* name)
{
    return (id)objc_getClass(name);
}

// 用 alloc + init 建一个对象，交回我们自己的一个引用
id ObjcAllocInit(const char* name)
{
    id cls = ObjcClass(name);
    if (cls == nil)
        return nil;
    id object = ((id (*)(id, SEL))objc_msgSend)(cls, sel_registerName("alloc"));
    if (object == nil)
        return nil;
    return ((id (*)(id, SEL))objc_msgSend)(object, sel_registerName("init"));
}

// 发一条不带参数、返回对象的消息
id MsgSendId(id receiver, const char* selector)
{
    return ((id (*)(id, SEL))objc_msgSend)(receiver, sel_registerName(selector));
}

// 发一条带一个对象参数的消息
void MsgSendIdArg(id receiver, const char* selector, id value)
{
    ((void (*)(id, SEL, id))objc_msgSend)(receiver, sel_registerName(selector), value);
}

// 发一条带一个 BOOL 参数的消息
void MsgSendBoolArg(id receiver, const char* selector, BOOL value)
{
    ((void (*)(id, SEL, BOOL))objc_msgSend)(receiver, sel_registerName(selector), value);
}

// 发一条带一个 NSUInteger 参数的消息
void MsgSendUIntArg(id receiver, const char* selector, NSUInteger value)
{
    ((void (*)(id, SEL, NSUInteger))objc_msgSend)(receiver, sel_registerName(selector), value);
}

// 发一条带一个 CGFloat 参数的消息
void MsgSendScaleArg(id receiver, const char* selector, CGFloat value)
{
    ((void (*)(id, SEL, CGFloat))objc_msgSend)(receiver, sel_registerName(selector), value);
}

// 发一条带一个 CGSize 参数的消息
void MsgSendSizeArg(id receiver, const char* selector, CGSize value)
{
    ((void (*)(id, SEL, CGSize))objc_msgSend)(receiver, sel_registerName(selector), value);
}

// 发一条不带参数、返回 CGFloat 的消息
CGFloat MsgSendScale(id receiver, const char* selector)
{
    return ((CGFloat (*)(id, SEL))objc_msgSend)(receiver, sel_registerName(selector));
}

// 自动释放池：声明见 platform_glue.hpp
AutoreleasePool::AutoreleasePool() : pool_(ObjcAllocInit("NSAutoreleasePool")) {}

AutoreleasePool::~AutoreleasePool()
{
    if (pool_ != nil)
        ((void (*)(id, SEL))objc_msgSend)(pool_, sel_registerName("drain"));
}
} // namespace detail

} // namespace vu
