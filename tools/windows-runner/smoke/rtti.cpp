// Build twice. MSVC emits separate type descriptors for the same types in
// the executable and in Core.dll, including the secondary base's vftable.
#include <typeinfo>
#include <string.h>

namespace sample {
struct Left { virtual int left() { return 1; } };
struct Right { virtual int right() { return 2; } };
class Widget : public Left, public Right {};
struct Item {};
struct Unrelated { virtual int none() { return 3; } };
template<class A, class B> struct Pair {};
}

extern "C" __declspec(dllimport) void __cdecl __std_type_info_destroy_list(__type_info_node *);

#ifdef CORE_RTTI
extern "C" __declspec(dllexport) const std::type_info *CoreType()
{
    sample::Widget w;
    sample::Right *base = &w;
    return &typeid(*base);
}
// An object whose vftables and descriptors belong to this DLL.
extern "C" __declspec(dllexport) sample::Right *CoreWidget()
{
    static sample::Widget w;
    return &w;
}
extern "C" __declspec(dllexport) const char *CoreName()
{
    return CoreType()->name();
}
extern "C" __declspec(dllexport) void CoreReleaseNames()
{
    __std_type_info_destroy_list(&__type_info_root_node);
}
#else
extern "C" __declspec(dllimport) const std::type_info *CoreType();
extern "C" __declspec(dllimport) const char *CoreName();
extern "C" __declspec(dllimport) sample::Right *CoreWidget();
extern "C" __declspec(dllimport) void CoreReleaseNames();

static const char *dll_name;
static const char *exe_name;

extern "C" int check_types()
{
    using namespace sample;
    Widget w;
    Left *base = &w;
    const auto &local = typeid(*base);
    const auto *other = CoreType();
    if (!other || &local == other || &local != &typeid(Widget) || local != *other) return 120;
    if (local.hash_code() != other->hash_code() || typeid(int).hash_code() != 0xaf64054c2966377bULL)
        return 121;
    exe_name = local.name();
    dll_name = CoreName();
    if (!exe_name || !dll_name || strcmp(exe_name, "class sample::Widget") ||
        strcmp(dll_name, exe_name) || other->name() != dll_name) return 122;
    if (strcmp(local.raw_name(), ".?AVWidget@sample@@") ||
        strcmp(typeid(const Item *).name(), "struct sample::Item const * __ptr64") ||
        strcmp(typeid(Pair<Item, Item>).name(), "struct sample::Pair<struct sample::Item,struct sample::Item>"))
        return 123;
    // Down, across and refused, first here and then on the DLL's object.
    Right *volatile rights[] = {&w, CoreWidget()};
    for (Right *right : rights) {
        Widget *whole = dynamic_cast<Widget *>(right);
        Left *across = dynamic_cast<Left *>(right);
        if (!whole || static_cast<Right *>(whole) != right || across != static_cast<Left *>(whole) ||
            across->left() != 1 || dynamic_cast<Unrelated *>(right) ||
            dynamic_cast<void *>(right) != whole) return 128;
    }
    if (strcmp(typeid(int).name(), "int") || typeid(int) == typeid(double)) return 124;
    return 0;
}

extern "C" int check_worker_names()
{
    return CoreName() == dll_name && typeid(sample::Widget).name() == exe_name;
}

extern "C" int release_names()
{
    CoreReleaseNames();
    if (typeid(sample::Widget).name() != exe_name ||
        strcmp(CoreName(), "class sample::Widget")) return 0;
    CoreReleaseNames();
    __std_type_info_destroy_list(&__type_info_root_node);
    return 1;
}
#endif
