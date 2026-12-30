// Compares kd_dynamic_cast with Microsoft's own dynamic_cast, on type
// information the real compiler made. In a Visual Studio x64 shell:
//   cl /std:c++17 /EHsc /GR /W4 test_cast.cpp src/msvc_cast.c
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <type_traits>
#include <typeinfo>
#pragma warning(disable:4435 4540 4584 4702) // Casts that have to fail are part of the test.

extern "C" void *kd_dynamic_cast(const void *, int32_t, const void *, const void *);
extern "C" void *kd_cast_to_void(const void *);
extern "C" uintptr_t seh_image_base(uintptr_t pc)
{
    static const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
    static const uintptr_t size =
        ((IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    return pc - base < size ? base : 0;
}

struct A { virtual ~A() {} int a = 0; };
struct B { virtual ~B() {} int b = 0; };
struct Plain { int p = 0; };
struct C : A { int c = 0; };
struct D : C { int d = 0; };
struct Late : Plain { virtual ~Late() {} };              // vftable moves the plain base
struct AB : A, B { int ab = 0; };
struct Deep : Plain, AB, Late { int deep = 0; };
struct Hidden : A, private B {};
struct HiddenLeaf : Hidden { };
struct L : A {}; struct R : A {};
struct Twice : L, R {};                                   // two A
struct VL : virtual A { int l = 0; }; struct VR : virtual A { int r = 0; };
struct Diamond : VL, VR { int x = 0; };
struct TwoDiamonds : L, Diamond, B { int y = 0; };        // one direct A, one virtual A
struct Below : TwoDiamonds { int z = 0; };
struct PrivateVirtual : private VL, VR {};
struct M1 : VL {}; struct M2 : VL {}; struct Many : M1, M2 {}; // two VL share one A
struct Other { virtual ~Other() {} };

static int checks, failures;
template<class To, class From> static void one(From *from, const char *what)
{
    if constexpr (std::is_base_of_v<To, From>) return; // Settled by the compiler.
    To *expected = dynamic_cast<To *>(from);
    // The compiler passes the vftable slot. In these classes, it is where the
    // class starts unless its first member is a table of virtual bases.
    for (int32_t slot = 0; slot < (int32_t)sizeof(From); slot += 8) {
        uintptr_t table = *(uintptr_t *)((char *)from + slot);
        if (!seh_image_base(table)) continue;
        uintptr_t p = *(uintptr_t *)(table - 8);
        if (!seh_image_base(p) || *(uint32_t *)p != 1 || *(uint32_t *)(p + 20) != p - seh_image_base(p)) continue;
        void *got = kd_dynamic_cast((char *)from + slot, slot, &typeid(From), &typeid(To));
        ++checks;
        if (got != expected) {
            ++failures;
            printf("%s: %s -> %s: expected %p, got %p\n", what, typeid(From).name(), typeid(To).name(), (void *)expected, got);
        }
        if (kd_cast_to_void((char *)from + slot) != dynamic_cast<void *>(from)) {
            ++failures;
            printf("%s: start of %s is wrong\n", what, typeid(From).name());
        }
    }
}
template<class From> static void all(From *f, const char *w)
{
    one<A>(f, w); one<B>(f, w); one<C>(f, w); one<D>(f, w); one<Late>(f, w); one<AB>(f, w);
    one<Deep>(f, w); one<Hidden>(f, w); one<HiddenLeaf>(f, w); one<L>(f, w); one<R>(f, w);
    one<Twice>(f, w); one<VL>(f, w); one<VR>(f, w); one<Diamond>(f, w); one<TwoDiamonds>(f, w);
    one<Below>(f, w); one<PrivateVirtual>(f, w); one<M1>(f, w); one<M2>(f, w); one<Many>(f, w);
    one<Other>(f, w);
}

// Casting while a class with virtual bases is still being built. Microsoft
// only supports it when the compiler stores how far A has moved.
#pragma vtordisp(push, 2)
struct Building : virtual A { Building(); ~Building() {} int u = 0; };
struct Built : Building, B { int v = 0; };
#pragma vtordisp(pop)
Building::Building() { all(static_cast<A *>(this), "constructor"); }

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    D d; all<A>(&d, "D"); all<C>(&d, "D");
    AB ab; all<A>(&ab, "AB"); all<B>(&ab, "AB");
    Deep deep; all<A>(&deep, "Deep"); all<B>(&deep, "Deep"); all<Late>(&deep, "Deep"); all<AB>(&deep, "Deep");
    HiddenLeaf h; all<A>(&h, "Hidden"); all<B>((B *)&h, "Hidden from private base"); all<Hidden>(&h, "Hidden");
    Twice t; all<A>(static_cast<L *>(&t), "Twice"); all<A>(static_cast<R *>(&t), "Twice"); all<L>(&t, "Twice");
    Diamond v; all<A>(&v, "Diamond"); all<VL>(&v, "Diamond"); all<VR>(&v, "Diamond");
    Below b; all<A>(static_cast<L *>(&b), "Below"); all<A>(static_cast<VR *>(&b), "Below");
    all<B>(&b, "Below"); all<Diamond>(&b, "Below"); all<VR>(&b, "Below");
    PrivateVirtual p; all<VR>(&p, "PrivateVirtual"); all<A>(static_cast<VR *>(&p), "PrivateVirtual");
    Many m; all<A>(&m, "Many"); all<M1>(&m, "Many"); all<VL>(static_cast<M2 *>(&m), "Many");
    Built built; all<A>(&built, "Built"); all<B>(&built, "Built");
    A a; all<A>(&a, "A"); Other o; all<Other>(&o, "Other");
    printf("%d casts compared, %d wrong\n", checks, failures);
    return failures || checks < 500;
}
