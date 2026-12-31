using Mono.Cecil;
using Mono.Cecil.Cil;

static class MonsterTrain
{
    // The Windows forward pass on GLES leaves only the blue targeting color on units.
    // Keep the game's clipping, dissolve, alpha and a hint of its selection tint. Source
    // the rest of the premultiplied color from the unit's own atlas and vertex color.
    public static byte[] CharacterColor(byte[] data)
    {
        var source = System.Text.Encoding.UTF8.GetString(data);
        int fragment = source.IndexOf("#ifdef FRAGMENT", StringComparison.Ordinal);
        int end = source.LastIndexOf("return;", StringComparison.Ordinal);
        string body = fragment >= 0 && end > fragment ? source[fragment..end] : "";
        if (!new[] { "_MainTex", "vs_TEXCOORD0", "vs_COLOR0", "SV_Target0" }.All(body.Contains))
            throw new InvalidDataException("Monster Train's character shaders have changed. Use the supported Windows build.");
        return System.Text.Encoding.UTF8.GetBytes(source.Insert(end, """
            highp vec3 atlas = texture(_MainTex, vs_TEXCOORD0.xy).rgb * vs_COLOR0.rgb;
            SV_Target0.rgb = mix(atlas * clamp(SV_Target0.a, 0.0, 1.0), SV_Target0.rgb, 0.15);

            """));
    }

    public static int Adapt(ModuleDefinition mod)
    {
        // The PC client registers as a provider only once desktop Steam is running. The game's
        // local save loader already uses AppManager.PlatformServices for files and directories.
        // Give the backup code that same instance if the provider notification hasn't arrived.
        var manager = mod.GetType("SaveManager");
        var load = manager?.Methods.SingleOrDefault(m => m.Name == "StartLoadingMetagame" && !m.IsStatic && m.HasBody);
        var services = manager?.Fields.SingleOrDefault(f => f.Name == "platformServices" && !f.IsStatic);
        var getter = load?.Body.Instructions.Select(i => i.Operand).OfType<MethodReference>()
            .FirstOrDefault(m => m.DeclaringType.FullName == "ShinyShoe.AppManager" && m.Name == "get_PlatformServices"
                && !m.HasThis && m.Parameters.Count == 0 && m.ReturnType.FullName == services?.FieldType.FullName);
        if (load == null || services == null || getter == null)
            throw new InvalidDataException("Monster Train's save system has changed. Use the supported Windows build.");
        var il = load.Body.GetILProcessor();
        var first = load.Body.Instructions[0];
        il.InsertBefore(first, il.Create(OpCodes.Ldarg_0));
        il.InsertBefore(first, il.Create(OpCodes.Ldfld, services));
        il.InsertBefore(first, il.Create(OpCodes.Brtrue, first));
        il.InsertBefore(first, il.Create(OpCodes.Ldarg_0));
        il.InsertBefore(first, il.Create(OpCodes.Call, getter));
        il.InsertBefore(first, il.Create(OpCodes.Stfld, services));

        // Use the game's built-in Unity decoder on a fresh profile. Existing settings
        // are still read normally and the player can change them from the settings page.
        var prefs = mod.GetType("PreferencesManager/PreferencesLocal/PreferenceLocalItems");
        var backend = prefs?.Fields.SingleOrDefault(f => f.Name == "pcVideoPlaybackBackend");
        var unity = mod.GetType("PreferencesManager/VideoPlaybackBackend")?.Fields.SingleOrDefault(f => f.Name == "Unity");
        var ctor = prefs?.Methods.SingleOrDefault(m => m.IsConstructor && !m.IsStatic && !m.HasParameters && m.HasBody);
        if (ctor == null || backend == null || unity?.Constant is not int choice ||
            backend.FieldType.FullName != unity.DeclaringType.FullName || ctor.Body.Instructions.Last().OpCode != OpCodes.Ret)
            throw new InvalidDataException("Monster Train's video settings have changed. Use the supported Windows build.");
        il = ctor.Body.GetILProcessor();
        var end = ctor.Body.Instructions.Last();
        il.InsertBefore(end, il.Create(OpCodes.Ldarg_0));
        il.InsertBefore(end, il.Create(OpCodes.Ldc_I4, choice));
        il.InsertBefore(end, il.Create(OpCodes.Stfld, backend));
        return 2;
    }
}
