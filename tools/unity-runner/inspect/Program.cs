// inspect <dll> members <Type> | il <Type> <Method> | find <substr> | refs <Type>::<member substring>
using Mono.Cecil;
var a = AssemblyDefinition.ReadAssembly(args[0]); var mod = a.MainModule;
switch (args[1]) {
case "members": { var t = mod.GetType(args[2]);
  foreach (var f in t.Fields) Console.WriteLine($"F {(f.IsStatic?"static ":"")}{f.FieldType.Name} {f.Name}");
  foreach (var m in t.Methods) Console.WriteLine($"M {m.Name}({string.Join(",", m.Parameters.Select(p=>p.ParameterType.Name))}) {m.Body?.Instructions.Count}");
  foreach (var n in t.NestedTypes) Console.WriteLine($"N {n.Name}"); break; }
case "il": { var t = mod.GetTypes().First(x => x.FullName == args[2]);
  foreach (var m in t.Methods.Where(m => m.Name == args[3] && m.HasBody)) { Console.WriteLine($"== {m.FullName}");
    foreach (var i in m.Body.Instructions) Console.WriteLine("  " + i); } break; }
case "asmrefs": foreach (var r in mod.AssemblyReferences) Console.WriteLine($"{r.Name} {r.Version}"); break;
case "strs": foreach (var t in mod.GetTypes()) foreach (var m in t.Methods.Where(m => m.HasBody))
  foreach (var i in m.Body.Instructions) if (i.Operand is string str && str.Contains(args[2])) Console.WriteLine($"{t.FullName}::{m.Name} \"{str}\""); break;
case "enum": foreach (var f in mod.GetTypes().First(x => x.FullName == args[2]).Fields.Where(f => f.HasConstant)) Console.WriteLine($"{f.Constant} {f.Name}"); break;
case "find": foreach (var t in mod.GetTypes()) { if (t.FullName.Contains(args[2])) Console.WriteLine("T " + t.FullName);
  foreach (var m in t.Methods) if (m.Name.Contains(args[2])) Console.WriteLine($"M {t.FullName}::{m.Name}"); } break;
case "refs": foreach (var t in mod.GetTypes()) foreach (var m in t.Methods.Where(m => m.HasBody))
  foreach (var i in m.Body.Instructions) if (i.Operand is MemberReference r && (r.DeclaringType?.Name + "::" + r.Name).Contains(args[2]))
    Console.WriteLine($"{t.FullName}::{m.Name} {i.OpCode} {r.Name}"); break;
}
