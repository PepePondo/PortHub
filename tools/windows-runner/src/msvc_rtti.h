#pragma once
#include <stdint.h>

// The VCRUNTIME name and hash helpers receive &type_info::_Data, just
// after the vtable pointer. __RTtypeid returns the whole descriptor.
typedef struct {
    const char *display;
    char raw[];
} kd_type_data;

const char *kd_type_name(kd_type_data *type, void *root);
uint64_t kd_type_hash(const kd_type_data *type);
void kd_type_destroy_list(void *root);
void *kd_typeid(const void *object);
void *kd_dynamic_cast(const void *slot, int32_t vfptr, const void *source, const void *target);
void *kd_cast_to_void(const void *slot);
