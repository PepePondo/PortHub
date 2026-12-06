// Typed view of the Wwise 2017.2 (bank v128) object hierarchy. Layouts were worked out from the game's banks:
// every object must parse to exactly its stored length (akdump "hirccheck").
using System;
using System.Collections.Generic;

namespace PortHub.AkPlayer
{
    public static class PropId
    {
        // Node/bus property ids in bank v128 (from the game's banks): actions use Delay/TransitionTime/Probability.
        public const byte Volume = 0x00, Lfe = 0x01, Pitch = 0x02, Lpf = 0x03, Hpf = 0x04, BusVolume = 0x05, MakeUpGain = 0x06, HdrThreshold = 0x1B, HdrRatio = 0x1C, HdrRelease = 0x1D,
            Priority = 0x07, PriorityDistanceOffset = 0x08, Delay = 0x0F, TransitionTime = 0x10, Probability = 0x11,
            Loop = 0x3A, InitialDelay = 0x3B;
    }

    public sealed class Props
    {
        public readonly List<byte> Ids = new List<byte>(); public readonly List<uint> Values = new List<uint>();
        public readonly List<byte> RangedIds = new List<byte>(); public readonly List<float> Min = new List<float>(), Max = new List<float>();
        public bool Has(byte id) { return Ids.IndexOf(id) >= 0; }
        public float F(byte id, float def) { int i = Ids.IndexOf(id); return i < 0 ? def : BitConverter.ToSingle(BitConverter.GetBytes(Values[i]), 0); }
        public int I(byte id, int def) { int i = Ids.IndexOf(id); return i < 0 ? def : (int)Values[i]; }
        public bool Range(byte id, out float min, out float max)
        {
            int i = RangedIds.IndexOf(id);
            if (i < 0) { min = max = 0; return false; }
            min = Min[i]; max = Max[i]; return true;
        }

        public static Props Read(ref Reader r, bool ranged = true)
        {
            var p = new Props();
            int n = r.U8();
            for (int i = 0; i < n; i++) p.Ids.Add(r.U8());
            for (int i = 0; i < n; i++) p.Values.Add(r.U32());
            if (!ranged) return p;
            n = r.U8();
            for (int i = 0; i < n; i++) p.RangedIds.Add(r.U8());
            for (int i = 0; i < n; i++) { p.Min.Add(r.F32()); p.Max.Add(r.F32()); }
            return p;
        }
    }

    public struct CurvePoint { public float X, Y; public uint Interp; }

    public sealed class RtpcCurve
    {
        public uint RtpcId; public byte RtpcType, Accum; public uint ParamId; public uint CurveId; public byte Scaling;
        public CurvePoint[] Points;

        public static RtpcCurve Read(ref Reader r)
        {
            var c = new RtpcCurve { RtpcId = r.U32(), RtpcType = r.U8(), Accum = r.U8(), ParamId = r.U8(), CurveId = r.U32(), Scaling = r.U8() };
            c.Points = ReadPoints(ref r, r.U16());
            return c;
        }
        public static CurvePoint[] ReadPoints(ref Reader r, int n)
        {
            var pts = new CurvePoint[n];
            for (int i = 0; i < n; i++) { pts[i].X = r.F32(); pts[i].Y = r.F32(); pts[i].Interp = r.U32(); }
            return pts;
        }
        public float Eval(float x) { return Curve.Eval(Points, x); }
    }

    public static class Curve
    {
        public static float Eval(CurvePoint[] p, float x)
        {
            if (p.Length == 0) return 0;
            if (x <= p[0].X) return p[0].Y;
            for (int i = 0; i + 1 < p.Length; i++)
                if (x <= p[i + 1].X)
                {
                    float t = (x - p[i].X) / Math.Max(1e-9f, p[i + 1].X - p[i].X);
                    if (p[i].Interp == 9) return p[i].Y;             // constant
                    return p[i].Y + (p[i + 1].Y - p[i].Y) * Shape(p[i].Interp, t);
                }
            return p[p.Length - 1].Y;
        }

        // Segment shapes, close to the authoring tool's curve types (0 log3, 1 sine, 2 log1, 3 inverted S,
        // 4 linear, 5 S, 6 exp1, 7 sine reciprocal, 8 exp3).
        static float Shape(uint type, float t)
        {
            switch (type)
            {
                case 0: return 1 - (1 - t) * (1 - t) * (1 - t);
                case 1: return (float)Math.Sin(t * Math.PI / 2);
                case 2: return 1 - (1 - t) * (1 - t);
                case 3: { float sc = (float)(1 - Math.Cos(t * Math.PI)) / 2; return Math.Max(0, Math.Min(1, 2 * t - sc)); }
                case 5: return (float)(1 - Math.Cos(t * Math.PI)) / 2;
                case 6: return t * t;
                case 7: return (float)(1 - Math.Cos(t * Math.PI / 2));
                case 8: return t * t * t;
                default: return t;
            }
        }
    }

    /// <summary>Distance curves: volume (stored as gain - 1, so -1 is silence), LPF and spread (percent).</summary>
    public sealed class AttenuationObj
    {
        public uint Id; public bool Cone;
        public sbyte[] Use = new sbyte[7];     // curve index per: dry volume, game wet, user wet, LPF, HPF, spread, focus
        public CurvePoint[][] Curves; public byte[] Scaling;
        public float MaxDistance;
        public CurvePoint[] CurveFor(int slot) { int i = Use[slot]; return i >= 0 && i < Curves.Length ? Curves[i] : null; }
    }

    public sealed class StateGroupRef { public uint GroupId; public byte SyncType; public uint[] States, StateObjs; }

    public class Node
    {
        public HircType Type; public uint Id;
        public uint ParentId, BusId;
        public Props Props;
        public byte AdvBits, VirtualBehavior, BelowThreshold, AdvBits2; public ushort MaxInstances;
        public List<StateGroupRef> States = new List<StateGroupRef>();
        public List<RtpcCurve> Rtpcs = new List<RtpcCurve>();
        public uint[] Children = new uint[0];
        public bool OverrideParentPositioning; public bool Is3D; public uint AttenuationId;

        public void ReadBase(ref Reader r)
        {
            r.U8();                                   // override parent FX
            int nfx = r.U8();
            if (nfx > 0) { r.U8(); r.Skip(nfx * 7); } // bypass bits; per effect: index, id, isShareSet, isRendered
            r.U8();                                   // override attachment params
            BusId = r.U32(); ParentId = r.U32();
            r.U8();                                   // priority bits
            Props = Props.Read(ref r);
            ReadPositioning(ref r);
            byte aux = r.U8();
            if ((aux & 0x08) != 0) r.Skip(16);        // four user aux sends
            AdvBits = r.U8(); VirtualBehavior = r.U8(); MaxInstances = r.U16(); BelowThreshold = r.U8(); AdvBits2 = r.U8();
            ReadStates(ref r, States);
            int nr = r.U16();
            for (int k = 0; k < nr; k++) Rtpcs.Add(RtpcCurve.Read(ref r));
        }

        /// <summary>State chunk: properties driven by states (id, accumulation, in-dB flag), then state groups.</summary>
        public static void ReadStates(ref Reader r, List<StateGroupRef> list)
        {
            int nStateProps = r.U8();
            r.Skip(nStateProps * 3);
            int nGroups = r.U8();
            for (int g = 0; g < nGroups; g++)
            {
                var sg = new StateGroupRef { GroupId = r.U32(), SyncType = r.U8() };
                int ns = r.U8(); sg.States = new uint[ns]; sg.StateObjs = new uint[ns];
                for (int k = 0; k < ns; k++) { sg.States[k] = r.U32(); sg.StateObjs[k] = r.U32(); }
                list.Add(sg);
            }
        }

        void ReadPositioning(ref Reader r)
        {
            byte bits = r.U8();
            OverrideParentPositioning = (bits & 1) != 0;
            if ((bits & 0x10) == 0) return;           // no 3D block (bit 4 marks it in these banks)
            byte bits3d = r.U8();
            Is3D = true;
            AttenuationId = r.U32();
            int e3dType = (bits >> 5) & 3;            // 0 emitter, else automated path
            if (e3dType != 0)
            {
                r.U8(); r.U32(); r.U32();             // path mode, transition time
                int nVerts = (int)r.U32(); r.Skip(nVerts * 16);
                int nItems = (int)r.U32(); r.Skip(nItems * 8);
                r.Skip(nItems * 12);                  // per-item range x/y/z
            }
        }

        public void ReadChildren(ref Reader r)
        {
            int n = (int)r.U32(); Children = new uint[n];
            for (int i = 0; i < n; i++) Children[i] = r.U32();
        }
    }

    public sealed class SoundNode : Node
    {
        public uint PluginId; public byte StreamType; public uint SourceId, MediaSize; public byte SourceBits;
    }

    public sealed class RanSeqNode : Node
    {
        public ushort LoopCount, LoopModMin, LoopModMax; public float TransitionTime, TransModMin, TransModMax;
        public ushort AvoidRepeat; public byte TransitionMode, RandomMode, Mode, Bits;
        public uint[] PlayIds; public int[] Weights;
        public bool IsSequence { get { return Mode == 1; } }
        public bool IsContinuous { get { return (Bits & 0x08) != 0; } }   // bits: 0 weights, 1 reset playlist, 2 restart backward, 3 continuous, 4 global
    }

    public sealed class SwitchNode : Node
    {
        public byte GroupType; public uint GroupId, DefaultSwitch; public byte ContinuousValidation;
        public Dictionary<uint, uint[]> Assign = new Dictionary<uint, uint[]>();
    }

    public sealed class LayerNode : Node
    {
        public sealed class Layer { public uint Id, RtpcId; public byte RtpcType; public List<RtpcCurve> Rtpcs = new List<RtpcCurve>(); public uint[] Assoc; public CurvePoint[][] AssocCurves; }
        public List<Layer> Layers = new List<Layer>(); public byte ContinuousValidation;
    }

    public sealed class Duck { public uint Bus; public float Volume; public int FadeOut, FadeIn; public byte Curve, Prop; }
    public sealed class BusNode : Node { public byte HdrBits; public float MaxDuck; public int Recovery; public List<Duck> Ducks = new List<Duck>(); }

    public sealed class ActionObj
    {
        public uint Id; public ushort ActionType; public uint Target; public bool TargetIsBus;
        public Props Props;
        public byte FadeCurve, SpecificBits; public uint Group, Value; public uint BankId;
        public float ValueBase, ValueMin, ValueMax; public byte ValueMeasure;
        public List<uint> Except = new List<uint>();
        public int Kind { get { return ActionType >> 8; } }  // 1 stop, 2 pause, 3 resume, 4 play, 0x12 state, 0x19 switch...
        public int Scope { get { return ActionType & 0xFF; } } // 1 game object, 2 global, 3 ... 4 all, 5 all except
    }

    public sealed class EventObj { public uint Id; public uint[] Actions; }

    public sealed class StateObj { public uint Id; public Dictionary<int, float> Props = new Dictionary<int, float>(); }

    // ---- music ----
    public sealed class Stinger { public uint TriggerId, SegmentId, SyncPlayAt, CueFilter; public int DontRepeat; public uint LookAhead; }

    public class MusicNode : Node
    {
        public byte MusicFlags;
        public double GridPeriod, GridOffset; public float Tempo; public byte BeatsPerBar, BeatValue; public byte MeterFlag;
        public List<Stinger> Stingers = new List<Stinger>();

        public void ReadMusicBase(ref Reader r)
        {
            MusicFlags = r.U8();
            ReadBase(ref r);
            ReadChildren(ref r);
            GridPeriod = r.F64(); GridOffset = r.F64(); Tempo = r.F32(); BeatsPerBar = r.U8(); BeatValue = r.U8(); MeterFlag = r.U8();
            int ns = (int)r.U32();
            for (int i = 0; i < ns; i++)
                Stingers.Add(new Stinger { TriggerId = r.U32(), SegmentId = r.U32(), SyncPlayAt = r.U32(), CueFilter = r.U32(), DontRepeat = r.S32(), LookAhead = r.U32() });
        }
    }

    public sealed class TransRule
    {
        public int[] Src, Dst;
        public int SrcTime, SrcFadeOffset; public uint SrcCurve, SyncType, SrcCue; public byte PlayPostExit;
        public int DstTime, DstFadeOffset; public uint DstCurve, DstCue, JumpToId; public ushort JumpType, EntryType; public byte PlayPreEntry, MatchCue;
        public bool HasTransObj; public uint TransSegment; public int TOFadeInTime, TOFadeInOffset, TOFadeOutTime, TOFadeOutOffset; public byte TOPlayPreEntry, TOPlayPostExit;
    }

    public class MusicTransNode : MusicNode
    {
        public List<TransRule> Rules = new List<TransRule>();
        public void ReadTransBase(ref Reader r)
        {
            ReadMusicBase(ref r);
            int nr = (int)r.U32();
            for (int i = 0; i < nr; i++)
            {
                var t = new TransRule();
                int ns = (int)r.U32(); t.Src = new int[ns]; for (int k = 0; k < ns; k++) t.Src[k] = r.S32();
                int nd = (int)r.U32(); t.Dst = new int[nd]; for (int k = 0; k < nd; k++) t.Dst[k] = r.S32();
                t.SrcTime = r.S32(); t.SrcCurve = r.U32(); t.SrcFadeOffset = r.S32(); t.SyncType = r.U32(); t.SrcCue = r.U32(); t.PlayPostExit = r.U8();
                t.DstTime = r.S32(); t.DstCurve = r.U32(); t.DstFadeOffset = r.S32(); t.DstCue = r.U32(); t.JumpToId = r.U32(); t.EntryType = r.U16();
                t.PlayPreEntry = r.U8(); t.MatchCue = r.U8();
                t.HasTransObj = r.U8() != 0;
                if (t.HasTransObj)
                {
                    t.TransSegment = r.U32();
                    t.TOFadeInTime = r.S32(); r.U32(); t.TOFadeInOffset = r.S32();
                    t.TOFadeOutTime = r.S32(); r.U32(); t.TOFadeOutOffset = r.S32();
                    t.TOPlayPreEntry = r.U8(); t.TOPlayPostExit = r.U8();
                }
                Rules.Add(t);
            }
        }
    }

    public sealed class MusicSegmentNode : MusicNode
    {
        public double Duration; public uint[] MarkerIds; public double[] MarkerPos;
        public double EntryCue { get { return MarkerPos.Length > 0 ? MarkerPos[0] : 0; } }
        public double ExitCue { get { return MarkerPos.Length > 1 ? MarkerPos[MarkerPos.Length - 1] : Duration; } }
    }

    public sealed class TrackClip { public uint TrackId, SourceId, EventId; public double PlayAt, BeginTrim, EndTrim, SrcDuration; }
    public sealed class ClipAutomation { public uint ClipIndex, AutoType; public CurvePoint[] Points; }

    public sealed class MusicTrackNode : Node
    {
        public byte MusicFlags; public List<SoundNode> Sources = new List<SoundNode>(); public List<TrackClip> Clips = new List<TrackClip>();
        public uint NumSubTracks; public List<ClipAutomation> Automation = new List<ClipAutomation>();
        public byte TrackType; public int LookAhead;
        // switch tracks (type 3)
        public byte SwGroupType; public uint SwGroupId, SwDefault; public uint[] SwAssoc;
        public int SwFadeOutTime, SwFadeInTime; public uint SwFadeOutCurve, SwFadeInCurve; public int SwFadeOutOffset, SwFadeInOffset; public uint SwSyncType, SwCue;
    }

    public sealed class MusicSwitchNode : MusicTransNode
    {
        public byte ContinuePlayback; public uint[] GroupIds; public byte[] GroupTypes; public byte TreeMode;
        public struct TreeNode { public uint Key; public ushort ChildIndex, ChildCount; public uint AudioNode; public ushort Weight, Probability; }
        public TreeNode[] Tree;
    }

    public sealed class PlaylistItem
    {
        public uint SegmentId, ItemId; public uint RsType; public short Loop, LoopMin, LoopMax; public uint Weight; public ushort AvoidRepeat; public byte UseWeight, Shuffle;
        public List<PlaylistItem> Children = new List<PlaylistItem>();
    }

    public sealed class MusicRanSeqNode : MusicTransNode { public PlaylistItem Root; }

    public static class HircParser
    {
        public static object Parse(HircObject o)
        {
            var r = new Reader(o.Data, o.Offset);
            object res;
            switch (o.Type)
            {
                case HircType.Sound:
                {
                    var s = new SoundNode(); ReadSource(ref r, s); s.ReadBase(ref r); res = s; break;
                }
                case HircType.RanSeqCntr:
                {
                    var n = new RanSeqNode(); n.ReadBase(ref r);
                    n.LoopCount = r.U16(); n.LoopModMin = r.U16(); n.LoopModMax = r.U16();
                    n.TransitionTime = r.F32(); n.TransModMin = r.F32(); n.TransModMax = r.F32();
                    n.AvoidRepeat = r.U16(); n.TransitionMode = r.U8(); n.RandomMode = r.U8(); n.Mode = r.U8(); n.Bits = r.U8();
                    n.ReadChildren(ref r);
                    int np = r.U16(); n.PlayIds = new uint[np]; n.Weights = new int[np];
                    for (int i = 0; i < np; i++) { n.PlayIds[i] = r.U32(); n.Weights[i] = r.S32(); }
                    res = n; break;
                }
                case HircType.SwitchCntr:
                {
                    var n = new SwitchNode(); n.ReadBase(ref r);
                    n.GroupType = r.U8(); n.GroupId = r.U32(); n.DefaultSwitch = r.U32(); n.ContinuousValidation = r.U8();
                    n.ReadChildren(ref r);
                    int ng = (int)r.U32();
                    for (int i = 0; i < ng; i++)
                    {
                        uint sw = r.U32(); int ni = (int)r.U32(); var items = new uint[ni];
                        for (int k = 0; k < ni; k++) items[k] = r.U32();
                        n.Assign[sw] = items;
                    }
                    int nparams = (int)r.U32();
                    r.Skip(nparams * 14);          // node id, 2 flag bytes, fade out, fade in
                    res = n; break;
                }
                case HircType.LayerCntr:
                {
                    var n = new LayerNode(); n.ReadBase(ref r); n.ReadChildren(ref r);
                    int nl = (int)r.U32();
                    for (int i = 0; i < nl; i++)
                    {
                        var l = new LayerNode.Layer { Id = r.U32() };
                        int nr = r.U16(); for (int k = 0; k < nr; k++) l.Rtpcs.Add(RtpcCurve.Read(ref r));
                        l.RtpcId = r.U32(); l.RtpcType = r.U8();
                        int na = (int)r.U32(); l.Assoc = new uint[na]; l.AssocCurves = new CurvePoint[na][];
                        for (int k = 0; k < na; k++) { l.Assoc[k] = r.U32(); l.AssocCurves[k] = RtpcCurve.ReadPoints(ref r, (int)r.U32()); }
                        n.Layers.Add(l);
                    }
                    n.ContinuousValidation = r.U8();
                    res = n; break;
                }
                case HircType.ActorMixer:
                {
                    var n = new Node(); n.ReadBase(ref r); n.ReadChildren(ref r); res = n; break;
                }
                case HircType.Action: res = ReadAction(ref r, o); break;
                case HircType.Event:
                {
                    int n = r.U8(); var e = new EventObj { Id = o.Id, Actions = new uint[n] };
                    for (int i = 0; i < n; i++) e.Actions[i] = r.U32();
                    res = e; break;
                }
                case HircType.State:
                {
                    var s = new StateObj { Id = o.Id };
                    int n = r.U16(); var ids = new int[n];
                    for (int i = 0; i < n; i++) ids[i] = r.U16();
                    for (int i = 0; i < n; i++) s.Props[ids[i]] = r.F32();
                    res = s; break;
                }
                case HircType.MusicSegment:
                {
                    var n = new MusicSegmentNode(); n.ReadMusicBase(ref r);
                    n.Duration = r.F64();
                    int nm = (int)r.U32(); n.MarkerIds = new uint[nm]; n.MarkerPos = new double[nm];
                    for (int i = 0; i < nm; i++) { n.MarkerIds[i] = r.U32(); n.MarkerPos[i] = r.F64(); int sl = (int)r.U32(); r.Skip(sl); }
                    res = n; break;
                }
                case HircType.MusicTrack: res = ReadTrack(ref r); break;
                case HircType.MusicSwitch:
                {
                    var n = new MusicSwitchNode(); n.ReadTransBase(ref r);
                    n.ContinuePlayback = r.U8();
                    int depth = (int)r.U32(); n.GroupIds = new uint[depth]; n.GroupTypes = new byte[depth];
                    for (int i = 0; i < depth; i++) n.GroupIds[i] = r.U32();
                    for (int i = 0; i < depth; i++) n.GroupTypes[i] = r.U8();
                    int size = (int)r.U32(); n.TreeMode = r.U8();
                    n.Tree = new MusicSwitchNode.TreeNode[size / 12];
                    for (int i = 0; i < n.Tree.Length; i++)
                    {
                        var t = new MusicSwitchNode.TreeNode { Key = r.U32() };
                        uint v = r.U32(); t.AudioNode = v; t.ChildIndex = (ushort)(v & 0xFFFF); t.ChildCount = (ushort)(v >> 16);
                        t.Weight = r.U16(); t.Probability = r.U16();
                        n.Tree[i] = t;
                    }
                    res = n; break;
                }
                case HircType.MusicRanSeq:
                {
                    var n = new MusicRanSeqNode(); n.ReadTransBase(ref r);
                    int count = (int)r.U32();
                    var flat = new List<PlaylistItem>();
                    for (int i = 0; i < count; i++)
                    {
                        var p = new PlaylistItem { SegmentId = r.U32(), ItemId = r.U32() };
                        int nc = (int)r.U32(); p.RsType = r.U32(); p.Loop = r.S16(); p.LoopMin = r.S16(); p.LoopMax = r.S16();
                        p.Weight = r.U32(); p.AvoidRepeat = r.U16(); p.UseWeight = r.U8(); p.Shuffle = r.U8();
                        p.Children.Capacity = nc; flat.Add(p);
                    }
                    int ix = 0; n.Root = count > 0 ? Tree(flat, ref ix) : null;
                    res = n; break;
                }
                case HircType.AudioBus: case HircType.AuxBus: res = ReadBus(ref r); break;
                case HircType.Attenuation:
                {
                    var a = new AttenuationObj { Id = o.Id };
                    byte cone = r.U8(); a.Cone = (cone & 1) != 0;
                    if (a.Cone) r.Skip(16);                       // inner/outer angle, max attenuation, cone LPF
                    for (int k = 0; k < 7; k++) a.Use[k] = (sbyte)r.U8();
                    int nc = r.U8(); a.Curves = new CurvePoint[nc][]; a.Scaling = new byte[nc];
                    for (int k = 0; k < nc; k++)
                    {
                        a.Scaling[k] = r.U8(); a.Curves[k] = RtpcCurve.ReadPoints(ref r, r.U16());
                        foreach (var pt in a.Curves[k]) a.MaxDistance = Math.Max(a.MaxDistance, pt.X);
                    }
                    int nr = r.U16();
                    for (int k = 0; k < nr; k++) RtpcCurve.Read(ref r);
                    res = a; break;
                }
                default: return null;
            }
            int end = o.Offset + o.Length;
            if (r.P != end) throw new FormatException(o.Type + " " + o.Id + ": parsed " + (r.P - o.Offset) + " of " + o.Length + " bytes");
            var node = res as Node; if (node != null) { node.Type = o.Type; node.Id = o.Id; }
            var act = res as ActionObj; if (act != null) act.Id = o.Id;
            return res;
        }

        static PlaylistItem Tree(List<PlaylistItem> flat, ref int ix)
        {
            var p = flat[ix++]; int nc = p.Children.Capacity; p.Children = new List<PlaylistItem>();
            for (int i = 0; i < nc; i++) p.Children.Add(Tree(flat, ref ix));
            return p;
        }

        static void ReadSource(ref Reader r, SoundNode s)
        {
            s.PluginId = r.U32(); s.StreamType = r.U8(); s.SourceId = r.U32(); s.MediaSize = r.U32(); s.SourceBits = r.U8();
            if ((s.PluginId & 0xF) == 2) { uint sz = r.U32(); r.Skip((int)sz); } // source plugin with parameter block
        }

        static MusicTrackNode ReadTrack(ref Reader r)
        {
            var t = new MusicTrackNode { MusicFlags = r.U8() };
            int ns = (int)r.U32();
            for (int i = 0; i < ns; i++) { var s = new SoundNode(); ReadSource(ref r, s); t.Sources.Add(s); }
            int nc = (int)r.U32();
            for (int i = 0; i < nc; i++)
                t.Clips.Add(new TrackClip { TrackId = r.U32(), SourceId = r.U32(), PlayAt = r.F64(), BeginTrim = r.F64(), EndTrim = r.F64(), SrcDuration = r.F64() });
            if (nc > 0) t.NumSubTracks = r.U32();
            int na = (int)r.U32();
            for (int i = 0; i < na; i++) { var a = new ClipAutomation { ClipIndex = r.U32(), AutoType = r.U32() }; a.Points = RtpcCurve.ReadPoints(ref r, (int)r.U32()); t.Automation.Add(a); }
            t.ReadBase(ref r);
            t.TrackType = r.U8();
            if (t.TrackType == 3)
            {
                t.SwGroupType = r.U8(); t.SwGroupId = r.U32(); t.SwDefault = r.U32();
                int n = (int)r.U32(); t.SwAssoc = new uint[n]; for (int i = 0; i < n; i++) t.SwAssoc[i] = r.U32();
                t.SwFadeOutTime = r.S32(); t.SwFadeOutCurve = r.U32(); t.SwFadeOutOffset = r.S32(); t.SwSyncType = r.U32(); t.SwCue = r.U32();
                t.SwFadeInTime = r.S32(); t.SwFadeInCurve = r.U32(); t.SwFadeInOffset = r.S32();
            }
            t.LookAhead = r.S32();
            return t;
        }

        static BusNode ReadBus(ref Reader r)
        {
            var b = new BusNode();
            b.ParentId = r.U32();
            if (b.ParentId == 0) r.U32();             // audio device share set
            b.Props = Props.Read(ref r, false);
            byte pos = r.U8();                         // positioning bits
            if ((pos & 0x10) != 0) { r.U8(); r.U32(); } // 3D bits, attenuation
            byte aux = r.U8(); if ((aux & 0x08) != 0) r.Skip(16);
            r.U8(); r.U16();                            // bus flags, max instances
            r.U32();                                    // channel config
            b.HdrBits = r.U8();                         // HDR bits
            b.Recovery = r.S32(); b.MaxDuck = r.F32();  // recovery time (ms), max duck volume (dB)
            int nDuck = (int)r.U32();
            for (int i = 0; i < nDuck; i++) b.Ducks.Add(new Duck { Bus = r.U32(), Volume = r.F32(), FadeOut = r.S32(), FadeIn = r.S32(), Curve = r.U8(), Prop = r.U8() });
            int nfx = r.U8();
            if (nfx > 0) { r.U8(); r.Skip(nfx * 7); }
            r.Skip(6);                                  // override attachment, mixer plugin id, mixer flag
            int nr = r.U16(); for (int k = 0; k < nr; k++) b.Rtpcs.Add(RtpcCurve.Read(ref r));
            Node.ReadStates(ref r, b.States);
            return b;
        }

        static ActionObj ReadAction(ref Reader r, HircObject o)
        {
            var a = new ActionObj { ActionType = r.U16(), Target = r.U32(), TargetIsBus = r.U8() != 0 };
            a.Props = Props.Read(ref r);
            switch (a.Kind)
            {
                case 0x04: a.FadeCurve = r.U8(); a.BankId = r.U32(); break;                         // play
                case 0x01: a.FadeCurve = r.U8(); a.SpecificBits = r.U8(); ReadExcept(ref r, a); break; // stop
                case 0x02: a.FadeCurve = r.U8(); a.SpecificBits = r.U8(); ReadExcept(ref r, a); break; // pause
                case 0x03: a.FadeCurve = r.U8(); a.SpecificBits = r.U8(); ReadExcept(ref r, a); break; // resume
                case 0x06: case 0x07: a.FadeCurve = r.U8(); ReadExcept(ref r, a); break;               // mute / unmute
                case 0x12: a.Group = r.U32(); a.Value = r.U32(); break;                              // set state
                case 0x19: a.Group = r.U32(); a.Value = r.U32(); break;                              // set switch
                case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x20: case 0x30: // set/reset pitch, volume, bus volume, LPF, ...
                    a.FadeCurve = r.U8();
                    if ((a.ActionType & 0xFF) >= 2 && (a.Kind == 0x09 || a.Kind == 0x0B || a.Kind == 0x0D || a.Kind == 0x0F)) { r.U8(); }
                    else { a.ValueMeasure = r.U8(); a.ValueBase = r.F32(); a.ValueMin = r.F32(); a.ValueMax = r.F32(); }
                    ReadExcept(ref r, a); break;
                case 0x13: case 0x14:                                                               // set / reset game parameter
                    a.FadeCurve = r.U8(); r.U8(); a.ValueMeasure = r.U8(); a.ValueBase = r.F32(); a.ValueMin = r.F32(); a.ValueMax = r.F32();
                    ReadExcept(ref r, a); break;
                case 0x1D: break;                                                                   // trigger
                case 0x1E: r.U8(); a.ValueBase = r.F32(); a.ValueMin = r.F32(); a.ValueMax = r.F32(); r.U8(); ReadExcept(ref r, a); break; // seek
                default: r.P = o.Offset + o.Length; break;                                          // unknown: skip
            }
            return a;
        }

        static void ReadExcept(ref Reader r, ActionObj a)
        {
            int n = r.U8();
            for (int i = 0; i < n; i++) { a.Except.Add(r.U32()); r.U8(); }
        }
    }
}
