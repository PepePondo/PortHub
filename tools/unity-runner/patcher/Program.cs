// Patches a Unity Mono game's managed assemblies so the Linux build runs on Unity's Android player.
// usage: patcher survey <ManagedDir>
//        env: PATCH_STREAMING=<dir> (required for asset bundles), diagnostics PATCH_NO_OCCLUSION, PATCH_NO_STENCIL,
//             PATCH_KEYLOG, PATCH_TRACE[_ALL]
//        patcher patch <SrcManagedDir> <DstManagedDir> <nativeLib1,nativeLib2,...>
using Mono.Cecil;
using Mono.Cecil.Cil;

var mode = args[0];
var src = args[1];
var resolver = new DefaultAssemblyResolver();
resolver.AddSearchDirectory(src);
var rp = new ReaderParameters { AssemblyResolver = resolver, ReadingMode = ReadingMode.Immediate };
var skip = new[] { "mscorlib", "System", "Mono.", "UnityEngine", "Boo.", "UnityScript" };

if (mode == "survey")
{
    foreach (var f in Directory.GetFiles(src, "*.dll"))
    {
        var n = Path.GetFileNameWithoutExtension(f);
        AssemblyDefinition a;
        try { a = AssemblyDefinition.ReadAssembly(f, rp); } catch { continue; }
        var mods = new Dictionary<string, int>();
        var cmd = new List<string>();
        foreach (var t in a.MainModule.GetTypes())
            foreach (var m in t.Methods)
            {
                if (m.IsPInvokeImpl && m.PInvokeInfo != null)
                {
                    var mn = m.PInvokeInfo.Module.Name;
                    mods[mn] = mods.GetValueOrDefault(mn) + 1;
                }
                if (!m.HasBody) continue;
                foreach (var i in m.Body.Instructions)
                    if (i.Operand is MethodReference r && r.DeclaringType.FullName == "System.Environment" &&
                        (r.Name == "get_CommandLine" || r.Name == "GetCommandLineArgs"))
                        cmd.Add($"{t.FullName}.{m.Name} -> {r.Name}");
            }
        if (mods.Count == 0 && cmd.Count == 0) continue;
        Console.WriteLine($"== {n}");
        foreach (var kv in mods) Console.WriteLine($"  pinvoke {kv.Key}: {kv.Value}");
        foreach (var c in cmd) Console.WriteLine($"  cmdline {c}");
    }
    return;
}

if (mode == "patch")
{
    var dst = args[2];
    var libs = new HashSet<string>(args[3].Split(','), StringComparer.OrdinalIgnoreCase);
    Directory.CreateDirectory(dst);
    foreach (var f in Directory.GetFiles(src, "*.dll"))
    {
        var n = Path.GetFileName(f);
        if (skip.Any(s => n.StartsWith(s))) continue;
        AssemblyDefinition a;
        try { a = AssemblyDefinition.ReadAssembly(f, rp); } catch { continue; }
        var mod = a.MainModule;
        int stubbed = 0, cmdFixed = 0;
        foreach (var t in mod.GetTypes())
            foreach (var m in t.Methods)
            {
                if (m.IsPInvokeImpl && m.PInvokeInfo != null && libs.Contains(StripExt(m.PInvokeInfo.Module.Name)))
                {
                    StubMethod(m, mod);
                    stubbed++;
                    continue;
                }
                if (!m.HasBody) continue;
                var il = m.Body.GetILProcessor();
                foreach (var i in m.Body.Instructions.ToList())
                {
                    // Asset bundles must be on normal storage: async texture uploads can't read them from inside the APK.
                    var sa = Environment.GetEnvironmentVariable("PATCH_STREAMING");
                    if (sa != null && i.Operand is MethodReference sr && sr.DeclaringType.FullName == "UnityEngine.Application" && sr.Name == "get_streamingAssetsPath")
                    { i.OpCode = OpCodes.Ldstr; i.Operand = sa; cmdFixed++; continue; }
                    if (i.Operand is not MethodReference r || r.DeclaringType.FullName != "System.Environment") continue;
                    if (r.Name == "get_CommandLine") { i.OpCode = OpCodes.Ldstr; i.Operand = "EtG.x86_64"; cmdFixed++; }
                    else if (r.Name == "GetCommandLineArgs")
                    {
                        // new string[] { "EtG.x86_64" }
                        var strT = mod.TypeSystem.String;
                        i.OpCode = OpCodes.Ldc_I4_1; i.Operand = null;
                        var a1 = il.Create(OpCodes.Newarr, strT);
                        var a2 = il.Create(OpCodes.Dup);
                        var a3 = il.Create(OpCodes.Ldc_I4_0);
                        var a4 = il.Create(OpCodes.Ldstr, "EtG.x86_64");
                        var a5 = il.Create(OpCodes.Stelem_Ref);
                        il.InsertAfter(i, a5); il.InsertAfter(i, a4); il.InsertAfter(i, a3); il.InsertAfter(i, a2); il.InsertAfter(i, a1);
                        cmdFixed++;
                    }
                }
            }
        // Enter the Gungeon: the foyer loader waits for the Wwise bank callback, which a stub never makes.
        // AttemptSoundEngineInitializationAsync becomes "AUDIO_ENABLED = true; return".
        var gm = mod.GetType("GameManager");
        var asyncInit = gm?.Methods.FirstOrDefault(m => m.Name == "AttemptSoundEngineInitializationAsync");
        var audioFlag = gm?.Fields.FirstOrDefault(f => f.Name == "AUDIO_ENABLED");
        if (asyncInit != null && audioFlag != null)
        {
            var il = asyncInit.Body.GetILProcessor();
            var first = asyncInit.Body.Instructions[0];
            il.InsertBefore(first, il.Create(OpCodes.Ldc_I4_1));
            il.InsertBefore(first, il.Create(OpCodes.Stsfld, audioFlag));
            il.InsertBefore(first, il.Create(OpCodes.Ret));
            cmdFixed++;
        }
        // Diagnostic (PATCH_NO_STENCIL=1): GameOptions.SupportsStencil -> false selects the game's no-stencil player shader.
        var stencil = mod.GetType("GameOptions")?.Methods.FirstOrDefault(m => m.Name == "get_SupportsStencil");
        if (stencil != null && Environment.GetEnvironmentVariable("PATCH_NO_STENCIL") == "1")
        {
            stencil.Body.Instructions.Clear(); stencil.Body.ExceptionHandlers.Clear();
            var sil = stencil.Body.GetILProcessor();
            sil.Emit(OpCodes.Ldc_I4_0); sil.Emit(OpCodes.Ret);
            cmdFixed++;
        }
        // Fog-of-war texture: created as ARGB32, which this player's Vulkan path uploads with the channels shuffled.
        // RGBA32 holds the same Color[] data without any reordering.
        var genOcc = mod.GetType("OcclusionLayer")?.Methods.FirstOrDefault(m => m.Name == "GenerateOcclusionTexture");
        if (genOcc != null)
            foreach (var i in genOcc.Body.Instructions)
                if (i.OpCode == OpCodes.Newobj && i.Operand is MethodReference ctorRef && ctorRef.DeclaringType.Name == "Texture2D" &&
                    i.Previous.OpCode == OpCodes.Ldc_I4_0 && i.Previous.Previous.OpCode == OpCodes.Ldc_I4_5)
                { i.Previous.Previous.OpCode = OpCodes.Ldc_I4_4; cmdFixed++; }
        // Diagnostic (PATCH_NO_OCCLUSION=1): skip the fog-of-war pass entirely.
        var occ = mod.GetType("Pixelator")?.Methods.FirstOrDefault(m => m.Name == "DoOcclusionUpdate");
        if (occ != null && Environment.GetEnvironmentVariable("PATCH_NO_OCCLUSION") == "1")
        {
            var i0 = occ.Body.Instructions[1]; // ldarg.0; ldfld DoOcclusionLayer
            var oil = occ.Body.GetILProcessor();
            oil.InsertBefore(i0, oil.Create(OpCodes.Pop));
            i0.OpCode = OpCodes.Ldc_I4_0; i0.Operand = null;
            cmdFixed++;
        }
        cmdFixed += Shims(mod);
        // InControl's Android controller layouts label the Xbox Start/View buttons "Menu"/"View"; games bind
        // Start/Back (what XInput reports on Windows). Relabel them so Start pauses and View opens Back actions.
        foreach (var t in mod.GetTypes().Where(t => t.Namespace == "InControl" && t.Name.Contains("Android")))
            foreach (var ctor in t.Methods.Where(m => m.IsConstructor && m.HasBody))
            {
                var ins = ctor.Body.Instructions;
                for (int k = 0; k + 1 < ins.Count; k++)
                    if (ins[k + 1].OpCode == OpCodes.Stfld && ins[k + 1].Operand is FieldReference fr && fr.Name == "Target" &&
                        fr.DeclaringType.Name == "InputControlMapping" && ins[k].OpCode == OpCodes.Ldc_I4_S &&
                        ins[k].Operand is sbyte sv && (sv == 106 || sv == 109))
                    { ins[k].Operand = (sbyte)(sv == 106 ? 101 : 100); cmdFixed++; }
            }
        // Diagnostic: log every Unity key/joystick-button press ("PORTHUB key JoystickButton10").
        var gmUpdate = gm?.Methods.FirstOrDefault(m => m.Name == "Update" && m.Parameters.Count == 0);
        if (gmUpdate != null && Environment.GetEnvironmentVariable("PATCH_KEYLOG") == "1")
        {
            var getKeyDown = mod.GetTypes().SelectMany(t => t.Methods).Where(m => m.HasBody).SelectMany(m => m.Body.Instructions)
                .Select(i => i.Operand as MethodReference).First(r => r != null && r.DeclaringType.FullName == "UnityEngine.Input" && r.Name == "GetKeyDown" && r.Parameters[0].ParameterType.Name == "KeyCode");
            var keyCodeT = getKeyDown.Parameters[0].ParameterType;
            var dbg = mod.GetTypeReferences().First(r => r.FullName == "UnityEngine.Debug").Resolve();
            var log = mod.ImportReference(dbg.Methods.First(x => x.Name == "Log" && x.Parameters.Count == 1));
            var strDef = new TypeReference("System", "String", mod, mod.TypeSystem.CoreLibrary).Resolve();
            var concat = mod.ImportReference(strDef.Methods.First(x => x.Name == "Concat" && x.Parameters.Count == 2 && x.Parameters[0].ParameterType.FullName == "System.Object"));
            var kl = new MethodDefinition("PortHubKeyLog", MethodAttributes.Private | MethodAttributes.Static, mod.TypeSystem.Void);
            gm!.Methods.Add(kl);
            var v = new VariableDefinition(mod.TypeSystem.Int32); kl.Body.Variables.Add(v); kl.Body.InitLocals = true;
            var k = kl.Body.GetILProcessor();
            var cond = k.Create(OpCodes.Ldloc, v); var body = k.Create(OpCodes.Ldloc, v); var next = k.Create(OpCodes.Ldloc, v);
            k.Emit(OpCodes.Ldc_I4_0); k.Emit(OpCodes.Stloc, v); k.Emit(OpCodes.Br, cond);
            k.Append(body); k.Emit(OpCodes.Call, getKeyDown); k.Emit(OpCodes.Brfalse, next);
            k.Emit(OpCodes.Ldstr, "PORTHUB key "); k.Emit(OpCodes.Ldloc, v); k.Emit(OpCodes.Box, keyCodeT); k.Emit(OpCodes.Call, concat); k.Emit(OpCodes.Call, log);
            k.Append(next); k.Emit(OpCodes.Ldc_I4_1); k.Emit(OpCodes.Add); k.Emit(OpCodes.Stloc, v);
            k.Append(cond); k.Emit(OpCodes.Ldc_I4, 510); k.Emit(OpCodes.Blt, body); k.Emit(OpCodes.Ret);
            var gil = gmUpdate.Body.GetILProcessor();
            gil.InsertBefore(gmUpdate.Body.Instructions[0], gil.Create(OpCodes.Call, kl));
            cmdFixed++;
        }
        if (Environment.GetEnvironmentVariable("PATCH_TRACE") == "1" && n == "Assembly-CSharp.dll") Trace(mod);
        if (stubbed == 0 && cmdFixed == 0) continue;
        a.Write(Path.Combine(dst, n));
        Console.WriteLine($"{n}: stubbed {stubbed} native calls, applied {cmdFixed} fixes");
    }
}

// Debug aid: logs "TRACE Type::Method #n" on the 1st, 2nd, 4th, 8th... call of Awake/Start/OnEnable/Update and coroutine steps.
static void Trace(ModuleDefinition mod)
{
    var dbg = mod.GetTypeReferences().First(r => r.FullName == "UnityEngine.Debug").Resolve();
    var log = mod.ImportReference(dbg.Methods.First(m => m.Name == "Log" && m.Parameters.Count == 1));
    var concat = mod.ImportReference(new MethodReference("Concat", mod.TypeSystem.String, mod.TypeSystem.String) { HasThis = false, Parameters = { new ParameterDefinition(mod.TypeSystem.Object), new ParameterDefinition(mod.TypeSystem.Object) } });
    var names = new HashSet<string> { "Awake", "Start", "OnEnable", "Update", "MoveNext" };
    int count = 0;
    foreach (var t in mod.GetTypes().ToList())
    {
        if (t.HasGenericParameters || t.IsInterface || (t.DeclaringType?.HasGenericParameters ?? false)) continue;
        var all = Environment.GetEnvironmentVariable("PATCH_TRACE_ALL") == "1";
        foreach (var m in t.Methods.Where(m => m.HasBody && !m.IsConstructor && !m.HasGenericParameters && (all || (names.Contains(m.Name) && !m.IsStatic && m.Parameters.Count == 0))).ToList())
        {
            var f = new FieldDefinition("__trace_" + (count++), FieldAttributes.Static | FieldAttributes.Private, mod.TypeSystem.Int32);
            t.Fields.Add(f);
            var il = m.Body.GetILProcessor();
            var first = m.Body.Instructions[0];
            var label = (t.DeclaringType != null ? t.DeclaringType.Name + "/" : "") + t.Name + "::" + m.Name + " #";
            var v = new VariableDefinition(mod.TypeSystem.Int32);
            m.Body.Variables.Add(v);
            m.Body.InitLocals = true;
            var seq = new List<Instruction> {
                il.Create(OpCodes.Ldsfld, f), il.Create(OpCodes.Ldc_I4_1), il.Create(OpCodes.Add), il.Create(OpCodes.Dup), il.Create(OpCodes.Stsfld, f), il.Create(OpCodes.Stloc, v),
                il.Create(OpCodes.Ldloc, v), il.Create(OpCodes.Ldloc, v), il.Create(OpCodes.Ldc_I4_1), il.Create(OpCodes.Sub), il.Create(OpCodes.And),
                il.Create(OpCodes.Brtrue, first),
                il.Create(OpCodes.Ldstr, "TRACE " + label), il.Create(OpCodes.Ldloc, v), il.Create(OpCodes.Box, mod.TypeSystem.Int32),
                il.Create(OpCodes.Call, concat), il.Create(OpCodes.Call, log),
            };
            foreach (var i in seq) il.InsertBefore(first, i);
        }
    }
    Console.WriteLine($"traced {count} methods");
}

// Redirects calls that behave differently on Android to small helpers added to the assembly:
// - Assembly.GetTypes(): throws ReflectionTypeLoadException there if any type can't load; the helper returns the
//   types that did load (and logs the first loader error), so FullInspector can still deserialize enemy behaviours.
// - Screen.resolutions: empty on Android; the helper returns the current resolution instead.
static int Shims(ModuleDefinition mod)
{
    MethodReference? FindCall(string type, string name) => mod.GetTypes().SelectMany(t => t.Methods).Where(m => m.HasBody)
        .SelectMany(m => m.Body.Instructions).Select(i => i.Operand as MethodReference)
        .FirstOrDefault(r => r != null && r.DeclaringType.FullName == type && r.Name == name);
    var getTypes = FindCall("System.Reflection.Assembly", "GetTypes");
    var getRes = FindCall("UnityEngine.Screen", "get_resolutions");
    if (getTypes == null && getRes == null) return 0;
    var host = new TypeDefinition("", "PortHubShims", TypeAttributes.Public | TypeAttributes.Abstract | TypeAttributes.Sealed | TypeAttributes.BeforeFieldInit, mod.TypeSystem.Object);
    mod.Types.Add(host);
    TypeDefinition Corlib(string ns, string n) => new TypeReference(ns, n, mod, mod.TypeSystem.CoreLibrary).Resolve();
    var dbg = mod.GetTypeReferences().FirstOrDefault(r => r.FullName == "UnityEngine.Debug")?.Resolve();
    var redirect = new Dictionary<string, MethodDefinition>();
    if (getTypes != null)
    {
        var typeArr = new ArrayType(mod.ImportReference(Corlib("System", "Type")));
        var rtle = Corlib("System.Reflection", "ReflectionTypeLoadException");
        var m = new MethodDefinition("SafeGetTypes", MethodAttributes.Public | MethodAttributes.Static | MethodAttributes.HideBySig, typeArr);
        m.Parameters.Add(new ParameterDefinition(getTypes.DeclaringType));
        host.Methods.Add(m);
        var b = m.Body; b.InitLocals = true;
        var vArr = new VariableDefinition(typeArr); var vE = new VariableDefinition(mod.ImportReference(rtle));
        var vI = new VariableDefinition(mod.TypeSystem.Int32); var vN = new VariableDefinition(mod.TypeSystem.Int32); var vRes = new VariableDefinition(typeArr);
        foreach (var v in new[] { vArr, vE, vI, vN, vRes }) b.Variables.Add(v);
        var il = b.GetILProcessor();
        var end = il.Create(OpCodes.Ldloc, vArr);
        var tryStart = il.Create(OpCodes.Ldarg_0);
        il.Append(tryStart); il.Emit(OpCodes.Callvirt, getTypes); il.Emit(OpCodes.Stloc, vArr); il.Emit(OpCodes.Leave, end);
        var catchStart = il.Create(OpCodes.Stloc, vE); il.Append(catchStart);
        var getLoader = mod.ImportReference(rtle.Methods.First(x => x.Name == "get_LoaderExceptions"));
        var getTypesProp = mod.ImportReference(rtle.Methods.First(x => x.Name == "get_Types"));
        if (dbg != null)
        {
            var log = mod.ImportReference(dbg.Methods.First(x => x.Name == "Log" && x.Parameters.Count == 1));
            var concat = mod.ImportReference(Corlib("System", "String").Methods.First(x => x.Name == "Concat" && x.Parameters.Count == 2 && x.Parameters[0].ParameterType.FullName == "System.Object"));
            var skip = il.Create(OpCodes.Nop);
            il.Emit(OpCodes.Ldloc, vE); il.Emit(OpCodes.Callvirt, getLoader); il.Emit(OpCodes.Ldlen); il.Emit(OpCodes.Brfalse, skip);
            il.Emit(OpCodes.Ldstr, "PORTHUB type load skipped: "); il.Emit(OpCodes.Ldloc, vE); il.Emit(OpCodes.Callvirt, getLoader);
            il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Ldelem_Ref); il.Emit(OpCodes.Call, concat); il.Emit(OpCodes.Call, log);
            il.Append(skip);
        }
        // arr = e.Types; count non-null; copy into res
        il.Emit(OpCodes.Ldloc, vE); il.Emit(OpCodes.Callvirt, getTypesProp); il.Emit(OpCodes.Stloc, vArr);
        il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Stloc, vN); il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Stloc, vI);
        var c1 = il.Create(OpCodes.Ldloc, vI); var c1body = il.Create(OpCodes.Ldloc, vArr); var c1next = il.Create(OpCodes.Ldloc, vI);
        il.Emit(OpCodes.Br, c1);
        il.Append(c1body); il.Emit(OpCodes.Ldloc, vI); il.Emit(OpCodes.Ldelem_Ref); il.Emit(OpCodes.Brfalse, c1next);
        il.Emit(OpCodes.Ldloc, vN); il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Add); il.Emit(OpCodes.Stloc, vN);
        il.Append(c1next); il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Add); il.Emit(OpCodes.Stloc, vI);
        il.Append(c1); il.Emit(OpCodes.Ldloc, vArr); il.Emit(OpCodes.Ldlen); il.Emit(OpCodes.Conv_I4); il.Emit(OpCodes.Blt, c1body);
        il.Emit(OpCodes.Ldloc, vN); il.Emit(OpCodes.Newarr, typeArr.ElementType); il.Emit(OpCodes.Stloc, vRes);
        il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Stloc, vN); il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Stloc, vI);
        var c2 = il.Create(OpCodes.Ldloc, vI); var c2body = il.Create(OpCodes.Ldloc, vArr); var c2next = il.Create(OpCodes.Ldloc, vI);
        il.Emit(OpCodes.Br, c2);
        il.Append(c2body); il.Emit(OpCodes.Ldloc, vI); il.Emit(OpCodes.Ldelem_Ref); il.Emit(OpCodes.Brfalse, c2next);
        il.Emit(OpCodes.Ldloc, vRes); il.Emit(OpCodes.Ldloc, vN); il.Emit(OpCodes.Ldloc, vArr); il.Emit(OpCodes.Ldloc, vI); il.Emit(OpCodes.Ldelem_Ref); il.Emit(OpCodes.Stelem_Ref);
        il.Emit(OpCodes.Ldloc, vN); il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Add); il.Emit(OpCodes.Stloc, vN);
        il.Append(c2next); il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Add); il.Emit(OpCodes.Stloc, vI);
        il.Append(c2); il.Emit(OpCodes.Ldloc, vArr); il.Emit(OpCodes.Ldlen); il.Emit(OpCodes.Conv_I4); il.Emit(OpCodes.Blt, c2body);
        il.Emit(OpCodes.Ldloc, vRes); il.Emit(OpCodes.Stloc, vArr);
        var catchEnd = il.Create(OpCodes.Leave, end); il.Append(catchEnd);
        il.Append(end); il.Emit(OpCodes.Ret);
        b.ExceptionHandlers.Add(new ExceptionHandler(ExceptionHandlerType.Catch)
        { TryStart = tryStart, TryEnd = catchStart, HandlerStart = catchStart, HandlerEnd = end, CatchType = mod.ImportReference(rtle) });
        redirect["System.Reflection.Assembly::GetTypes"] = m;
    }
    if (getRes != null)
    {
        var screen = getRes.DeclaringType.Resolve();
        var cur = mod.ImportReference(screen.Methods.First(x => x.Name == "get_currentResolution"));
        var resT = getRes.ReturnType; // Resolution[]
        var m = new MethodDefinition("Resolutions", MethodAttributes.Public | MethodAttributes.Static | MethodAttributes.HideBySig, resT);
        host.Methods.Add(m);
        var b = m.Body; var v = new VariableDefinition(resT); b.Variables.Add(v);
        var il = b.GetILProcessor(); var ok = il.Create(OpCodes.Ldloc, v);
        il.Emit(OpCodes.Call, getRes); il.Emit(OpCodes.Stloc, v);
        il.Emit(OpCodes.Ldloc, v); il.Emit(OpCodes.Ldlen); il.Emit(OpCodes.Brtrue, ok);
        il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Newarr, ((ArrayType)resT).ElementType); il.Emit(OpCodes.Stloc, v);
        il.Emit(OpCodes.Ldloc, v); il.Emit(OpCodes.Ldc_I4_0); il.Emit(OpCodes.Call, cur); il.Emit(OpCodes.Stelem_Any, ((ArrayType)resT).ElementType);
        il.Append(ok); il.Emit(OpCodes.Ret);
        redirect["UnityEngine.Screen::get_resolutions"] = m;
    }
    int n = 0;
    foreach (var t in mod.GetTypes()) if (t != host) foreach (var mm in t.Methods.Where(x => x.HasBody))
        foreach (var i in mm.Body.Instructions)
            if (i.Operand is MethodReference r && redirect.TryGetValue(r.DeclaringType.FullName + "::" + r.Name, out var to) && r.Parameters.Count == 0)
            { i.OpCode = OpCodes.Call; i.Operand = to; n++; }
    Console.WriteLine($"  shims: redirected {n} calls");
    return n;
}

static string StripExt(string s) { s = s.EndsWith(".dll") || s.EndsWith(".so") ? Path.GetFileNameWithoutExtension(s) : s; return s.StartsWith("lib") ? s[3..] : s; }

// Turns an extern P/Invoke into a managed method that returns a default value
// (AKRESULT methods return AK_Success, so Wwise setup code believes it worked).
static void StubMethod(MethodDefinition m, ModuleDefinition mod)
{
    m.PInvokeInfo = null;      // Cecil's setter turns PInvokeImpl back on, so clear the flag after
    m.IsPInvokeImpl = false;
    m.IsPreserveSig = false;
    m.ImplAttributes = MethodImplAttributes.IL | MethodImplAttributes.Managed;
    var body = new MethodBody(m) { InitLocals = true };
    m.Body = body;
    var il = body.GetILProcessor();
    var rt = m.ReturnType;
    foreach (var p in m.Parameters)
        if (p.IsOut && p.ParameterType is ByReferenceType br)
        {
            il.Emit(OpCodes.Ldarg, p);
            il.Emit(OpCodes.Initobj, br.ElementType);
        }
    if (rt.FullName == "System.Void") { il.Emit(OpCodes.Ret); return; }
    var resolved = rt.IsValueType ? rt.Resolve() : null;
    if (resolved != null && resolved.IsEnum && resolved.Name == "AKRESULT") { il.Emit(OpCodes.Ldc_I4_1); il.Emit(OpCodes.Ret); return; }
    var v = new VariableDefinition(rt);
    body.Variables.Add(v);
    il.Emit(OpCodes.Ldloc, v);
    il.Emit(OpCodes.Ret);
}
