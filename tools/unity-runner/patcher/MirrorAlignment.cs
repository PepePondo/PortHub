using Mono.Cecil;
using Mono.Cecil.Cil;
using Mono.Cecil.Rocks;

// Mirror's packed byte stream has no natural alignment. Mono on armv7 can fault on
// ldobj/stobj of a float at an odd address, even in local single-player sessions.
// Keep the original bounds checks, pin, offsets and wire format. Only replace the
// typed access with an unaligned block copy to or from an aligned stack local.
static class MirrorAlignment
{
    public static int Apply(ModuleDefinition mod)
    {
        Copy(mod, "Mirror.NetworkReader", "ReadBlittable", false);
        Copy(mod, "Mirror.NetworkWriter", "WriteBlittable", true);
        return 2;
    }

    static void Copy(ModuleDefinition mod, string type, string name, bool write)
    {
        var method = mod.GetType(type)?.Methods.SingleOrDefault(m => m.Name == name && m.HasBody && m.GenericParameters.Count == 1);
        if (method == null) throw new IOException($"Unsupported Mirror version: missing {name}");
        var body = method.Body;
        var t = method.GenericParameters[0];
        var access = body.Instructions.SingleOrDefault(i => i.OpCode == (write ? OpCodes.Stobj : OpCodes.Ldobj) && i.Operand == t);
        if (access == null || !body.Instructions.Any(i => i.OpCode == OpCodes.Ldelema && i.Operand is TypeReference { MetadataType: MetadataType.Byte }))
            throw new IOException($"Unsupported Mirror version: cannot find the packed access in {name}");

        body.SimplifyMacros();
        var value = new VariableDefinition(t);
        body.Variables.Add(value);
        var il = body.GetILProcessor();
        var cursor = access;
        void Emit(Instruction next) { il.InsertAfter(cursor, next); cursor = next; }
        if (write)
        {
            // Stack: destination, value. Keep the destination below the local's address.
            access.OpCode = OpCodes.Stloc;
            access.Operand = value;
            Emit(il.Create(OpCodes.Ldloca, value));
        }
        else
        {
            var source = new VariableDefinition(mod.TypeSystem.UIntPtr);
            body.Variables.Add(source);
            access.OpCode = OpCodes.Stloc;
            access.Operand = source;
            Emit(il.Create(OpCodes.Ldloca, value));
            Emit(il.Create(OpCodes.Ldloc, source));
        }
        Emit(il.Create(OpCodes.Sizeof, t));
        Emit(il.Create(OpCodes.Unaligned, (byte)1));
        Emit(il.Create(OpCodes.Cpblk));
        if (!write) Emit(il.Create(OpCodes.Ldloc, value));
        body.OptimizeMacros();
    }
}
