// Resolved runner entries only. Also defines the entry order in leaf_imports.S.
LEAF(shim_core_table, TlsGetValue)
LEAF(shim_core_table, TlsSetValue)
LEAF(shim_core_table, GetCurrentThreadId)
LEAF(shim_core_table, GetLastError)
LEAF(shim_core_table, SetLastError)
LEAF(hades_crt, memcpy)
LEAF(hades_crt, memmove)
