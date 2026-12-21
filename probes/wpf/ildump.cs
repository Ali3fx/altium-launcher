// Lists the methods of a .NET assembly whose code refers to given members, with the calls,
// field accesses and constants in them, in order: a rough decompiler to see what a piece of
// Altium's code checks.
//   ildump.exe <assembly> [--full] <member substring>...    e.g. ildump.exe X.dll get_RightButton CaptureMouse
//   =Type.Method selects that method itself; --full prints every instruction, not only calls, fields, constants and branches
// Dependencies are looked up next to the assembly.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using System.Collections.Generic;

static class Program
{
    static readonly Dictionary<short, OpCode> Ops = typeof(OpCodes).GetFields(BindingFlags.Public | BindingFlags.Static)
        .Select(f => (OpCode)f.GetValue(null)).ToDictionary(o => o.Value);

    static string Describe(Module m, int token, Type[] targs, Type[] margs)
    {
        try
        {
            var member = m.ResolveMember(token, targs, margs);
            return (member.DeclaringType != null ? member.DeclaringType.Name + "." : "") + member.Name;
        }
        catch (Exception e) { return "token " + token.ToString("x8") + " (" + e.GetType().Name + ")"; }
    }

    static List<string> Disasm(MethodBase method)
    {
        var lines = new List<string>();
        var body = method.GetMethodBody();
        if (body == null) return lines;
        var il = body.GetILAsByteArray(); var m = method.Module;
        var targs = method.DeclaringType != null && method.DeclaringType.IsGenericType ? method.DeclaringType.GetGenericArguments() : Type.EmptyTypes;
        var margs = method.IsGenericMethod ? method.GetGenericArguments() : Type.EmptyTypes;
        for (int i = 0; i < il.Length;)
        {
            int at = i; short code = il[i++];
            if (code == 0xfe) code = (short)(0xfe00 | il[i++]);
            if (!Ops.TryGetValue(code, out var op)) { lines.Add($"  {at:x4} ?? {code:x}"); break; }
            string arg = "";
            switch (op.OperandType)
            {
                case OperandType.InlineMethod: case OperandType.InlineField: case OperandType.InlineType: case OperandType.InlineTok:
                    arg = Describe(m, BitConverter.ToInt32(il, i), targs, margs); i += 4; break;
                case OperandType.InlineString:
                    try { arg = "\"" + m.ResolveString(BitConverter.ToInt32(il, i)) + "\""; } catch { arg = "string?"; } i += 4; break;
                case OperandType.InlineI: arg = BitConverter.ToInt32(il, i).ToString(); i += 4; break;
                case OperandType.InlineI8: arg = BitConverter.ToInt64(il, i).ToString(); i += 8; break;
                case OperandType.InlineR: arg = BitConverter.ToDouble(il, i).ToString(); i += 8; break;
                case OperandType.ShortInlineR: arg = BitConverter.ToSingle(il, i).ToString(); i += 4; break;
                case OperandType.InlineBrTarget: arg = "-> " + (i + 4 + BitConverter.ToInt32(il, i)).ToString("x4"); i += 4; break;
                case OperandType.ShortInlineBrTarget: arg = "-> " + (i + 1 + (sbyte)il[i]).ToString("x4"); i += 1; break;
                case OperandType.ShortInlineI: arg = ((sbyte)il[i]).ToString(); i += 1; break;
                case OperandType.ShortInlineVar: arg = il[i].ToString(); i += 1; break;
                case OperandType.InlineVar: arg = BitConverter.ToInt16(il, i).ToString(); i += 2; break;
                case OperandType.InlineSwitch: { int n = BitConverter.ToInt32(il, i); i += 4 + 4 * n; arg = "switch " + n; break; }
                case OperandType.InlineSig: i += 4; break;
            }
            lines.Add($"  {at:x4} {op.Name,-10} {arg}");
        }
        return lines;
    }

    static int Main(string[] args)
    {
        var dir = Path.GetDirectoryName(Path.GetFullPath(args[0]));
        AppDomain.CurrentDomain.AssemblyResolve += (o, e) =>
        {
            var p = Path.Combine(dir, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(p) ? Assembly.LoadFrom(p) : null;
        };
        var asm = Assembly.LoadFrom(args[0]);
        Type[] types;
        try { types = asm.GetTypes(); } catch (ReflectionTypeLoadException e) { types = e.Types.Where(t => t != null).ToArray(); }
        bool full = args.Contains("--full");
        var wanted = args.Skip(1).Where(a => a != "--full").ToArray();
        foreach (var t in types)
        {
            MethodBase[] methods;
            try { methods = t.GetMethods(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly)
                    .Cast<MethodBase>().Concat(t.GetConstructors(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static)).ToArray(); }
            catch { continue; }
            foreach (var mb in methods)
            {
                List<string> lines;
                try { lines = Disasm(mb); } catch (Exception e) { lines = new List<string> { "  (" + e.Message + ")" }; }
                // "=Name" selects methods by name instead of by what they refer to
                bool byName = wanted.Any(w => w.StartsWith("=") && (t.Name + "." + mb.Name).EndsWith(w.Substring(1)));
                if (!byName && !lines.Any(l => wanted.Any(w => !w.StartsWith("=") && l.Contains(w)))) continue;
                Console.WriteLine("== " + t.FullName + "." + mb.Name);
                foreach (var l in lines)
                    if (full || l.Contains("call") || l.Contains("ld") && (l.Contains("fld") || l.Contains("str") || l.Contains("c.i4") || l.Contains("c.r")) || l.Contains("newobj") || l.Contains(" b") || l.Contains("ret"))
                        Console.WriteLine(l);
            }
        }
        return 0;
    }
}
