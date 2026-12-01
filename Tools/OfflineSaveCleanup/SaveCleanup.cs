using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SecondOverclock
{
    public sealed class CleanupResult
    {
        public readonly SortedDictionary<string, int> Removed = new SortedDictionary<string, int>();
        public int Changelist { get; internal set; }
        public int Total { get { return Removed.Values.Sum(); } }
        internal readonly byte[] Bytes;

        internal CleanupResult(byte[] bytes) { Bytes = bytes; }
    }

    public static class SaveCleanup
    {
        private const int MaxFileBytes = 64 * 1024 * 1024;
        private const string CatalogHeader = "# Second Overclock offline save cleanup identity list v1";
        private enum Kind { Root, Schematic, Protected }
        private enum Layout { Player, Schematic, Character, Loadout, Selection }

        private sealed class Identity
        {
            public ulong Last;
            public Kind Kind;
            public string Text;
        }

        private sealed class Catalog
        {
            private readonly Dictionary<ulong, List<Identity>> entries = new Dictionary<ulong, List<Identity>>();

            public Catalog(string path)
            {
                string[] lines = File.ReadAllLines(path);
                Require(lines.Length > 1 && lines[0] == CatalogHeader, "Invalid identity list.");
                var seen = new HashSet<string>(StringComparer.Ordinal);
                foreach (string line in lines)
                {
                    if (line.StartsWith("#", StringComparison.Ordinal) || line.Length == 0) continue;
                    string[] fields = line.Split(' ');
                    int code;
                    Require(fields.Length == 3 && Int32.TryParse(fields[1], out code) && code > 0 &&
                        fields[2].Length == 32 && fields[2].All(c => "0123456789ABCDEF".IndexOf(c) >= 0) &&
                        seen.Add(fields[2]), "Invalid or repeated identity list row.");
                    Kind kind;
                    switch (fields[0])
                    {
                        case "root": kind = Kind.Root; break;
                        case "schematic": kind = Kind.Schematic; break;
                        case "protected": kind = Kind.Protected; break;
                        default: throw new InvalidDataException("Unknown identity category.");
                    }
                    byte[] serialized = new byte[16];
                    for (int word = 0; word < 4; word++)
                    {
                        uint number = Convert.ToUInt32(fields[2].Substring(word * 8, 8), 16);
                        Array.Copy(BitConverter.GetBytes(number), 0, serialized, word * 4, 4);
                    }
                    ulong first = BitConverter.ToUInt64(serialized, 0);
                    List<Identity> bucket;
                    if (!entries.TryGetValue(first, out bucket))
                        entries.Add(first, bucket = new List<Identity>());
                    bucket.Add(new Identity { Last = BitConverter.ToUInt64(serialized, 8), Kind = kind, Text = fields[2] });
                }
                Require(seen.Count > 0, "Empty identity list.");
            }

            public Identity Find(byte[] bytes, int position)
            {
                List<Identity> bucket;
                if (!entries.TryGetValue(BitConverter.ToUInt64(bytes, position), out bucket)) return null;
                ulong last = BitConverter.ToUInt64(bytes, position + 8);
                foreach (Identity candidate in bucket)
                    if (candidate.Last == last) return candidate;
                return null;
            }
        }

        private sealed class Tag
        {
            public string Name, Type, FirstType, SecondType;
            public int SizeOffset, Index, Start, End;
            public int Size { get { return End - Start; } }
        }

        private sealed class Edit
        {
            public readonly int Position, Length;
            public readonly byte[] Replacement;

            public Edit(int position, int length, byte[] replacement)
            {
                Position = position;
                Length = length;
                Replacement = replacement;
            }
        }

        private sealed class Parser
        {
            private readonly byte[] bytes;
            private readonly Catalog catalog;
            private readonly CleanupResult result;
            private readonly List<Edit> edits = new List<Edit>();
            private readonly HashSet<int> approved = new HashSet<int>();

            public Parser(byte[] bytes, Catalog catalog)
            {
                this.bytes = bytes;
                this.catalog = catalog;
                result = new CleanupResult(bytes);
            }

            public CleanupResult Plan(out List<Edit> plan)
            {
                Require(bytes.Length >= 22 && Int32At(0) == 0x53415647, "Expected an uncompressed GVAS save.");
                Require(Int32At(4) == 2 && Int32At(8) == 522 &&
                    BitConverter.ToUInt16(bytes, 12) == 4 && BitConverter.ToUInt16(bytes, 14) == 27 &&
                    BitConverter.ToUInt16(bytes, 16) == 2, "Unsupported GVAS or Unreal Engine version.");
                result.Changelist = Int32At(18) & Int32.MaxValue;
                Require(result.Changelist == 148500 || result.Changelist == 150580 || result.Changelist == 158958,
                    "Unverified game changelist " + result.Changelist + ". Restore a known-good save or wait for tool support.");

                int p = 22;
                string branch = ReadString(ref p, bytes.Length);
                Require(branch == "main", "Unsupported Unreal Engine branch.");
                Require(ReadInt(ref p, bytes.Length) == 3, "Unsupported custom version format.");
                int versions = ReadInt(ref p, bytes.Length);
                Require(versions >= 0 && versions <= 4096, "Invalid custom version count.");
                Skip(ref p, versions * 20, bytes.Length);
                Require(ReadString(ref p, bytes.Length) == "/Script/FSD.FSDSaveGame",
                    "Expected a Deep Rock Galactic player save.");
                ReadObject(ref p, bytes.Length, Layout.Player);
                Require(bytes.Length - p == 4 && Int32At(p) == 0, "Unsupported save trailer.");

                // An ID outside a verified field may be a reference the tool cannot safely fix.
                for (int offset = 0; offset <= bytes.Length - 16; offset++)
                {
                    Identity id = catalog.Find(bytes, offset);
                    if (id == null) continue;
                    if (id.Kind == Kind.Protected)
                        throw new InvalidDataException("Ambiguous native/mod GUID " + id.Text + ". Restore a known-good save.");
                    Require(approved.Contains(offset), "Second Overclock GUID " + id.Text +
                        " appears outside a supported field. Restore a known-good save.");
                }
                plan = edits;
                return result;
            }

            private int ReadObject(ref int p, int limit, Layout layout)
            {
                int totalDelta = 0;
                var seen = new HashSet<string>(StringComparer.Ordinal);
                bool versionRecognized = false;
                Tag tag;
                while ((tag = ReadTag(ref p, limit)) != null)
                {
                    int delta = 0;
                    string name = tag.Name;
                    // Only descend through the FSD fields whose wire layouts are known.
                    if (layout == Layout.Player && name == "VersionNumber")
                    {
                        NeedUnique(tag, seen);
                        Require(tag.Type == "IntProperty" && tag.Size == 4 && Int32At(tag.Start) == 2,
                            "Unsupported FSD player save version.");
                        versionRecognized = true;
                    }
                    else if (layout == Layout.Player && name == "PurchasedItemUpgrades")
                    {
                        NeedUnique(tag, seen);
                        delta = FilterGuids(tag, Kind.Root);
                    }
                    else if (layout == Layout.Player && name == "SchematicSave")
                    {
                        NeedUnique(tag, seen);
                        delta = ReadStruct(tag, "SchematicSave", Layout.Schematic);
                    }
                    else if (layout == Layout.Player && name == "CharacterSaves")
                    {
                        NeedUnique(tag, seen);
                        delta = ReadStructArray(tag, "CharacterSave", Layout.Character);
                    }
                    else if ((layout == Layout.Player || layout == Layout.Character) && name == "ItemUpgradeLoadouts")
                    {
                        NeedUnique(tag, seen);
                        delta = ReadStructArray(tag, "UpgradeLoadout", Layout.Loadout);
                    }
                    else if (layout == Layout.Character && name == "RandomItemUpgradeLoadouts")
                    {
                        NeedUnique(tag, seen);
                        delta = ReadStruct(tag, "UpgradeLoadout", Layout.Loadout);
                    }
                    else if (layout == Layout.Loadout && name == "Loadout")
                    {
                        NeedUnique(tag, seen);
                        delta = ReadLoadoutMap(tag);
                    }
                    else if (layout == Layout.Schematic && (name == "OwnedSchematics" || name == "ForgedSchematics"))
                    {
                        NeedUnique(tag, seen);
                        delta = FilterGuids(tag, Kind.Schematic);
                    }
                    else if (layout == Layout.Schematic && name == "PendingReward")
                    {
                        NeedUnique(tag, seen);
                        ClearGuid(tag, Kind.Schematic);
                    }
                    else if (layout == Layout.Selection && (name == "EquippedUpgrades" || name == "PermanentUpgrades"))
                    {
                        NeedUnique(tag, seen);
                        delta = FilterGuids(tag, Kind.Root);
                    }
                    else if (layout == Layout.Selection && name == "EquippedOverclock")
                    {
                        NeedUnique(tag, seen);
                        ClearGuid(tag, Kind.Root);
                    }
                    if (delta != 0) SetInt(tag.SizeOffset, tag.Size + delta);
                    totalDelta += delta;
                    p = tag.End;
                }
                Require(layout != Layout.Player || versionRecognized, "Missing FSD player save version.");
                return totalDelta;
            }

            private static void NeedUnique(Tag tag, HashSet<string> seen)
            {
                Require(tag.Index == 0 && seen.Add(tag.Name), "Ambiguous or repeated field " + tag.Name + ".");
            }

            private int ReadStruct(Tag tag, string type, Layout layout)
            {
                NeedType(tag, "StructProperty", type);
                int p = tag.Start;
                int delta = ReadObject(ref p, tag.End, layout);
                Require(p == tag.End, "Invalid struct size for " + tag.Name + ".");
                return delta;
            }

            private int ReadStructArray(Tag tag, string type, Layout layout)
            {
                int p = tag.Start;
                int count = StartArray(tag, ref p);
                if (count == 0 && p == tag.End) return 0;
                Tag inner = ReadArrayItemTag(tag, type, ref p);
                Require(count <= (tag.End - p) / 9, "Invalid struct array count for " + tag.Name + ".");
                int delta = 0;
                for (int index = 0; index < count; index++) delta += ReadObject(ref p, inner.End, layout);
                Require(p == inner.End, "Invalid struct array size for " + tag.Name + ".");
                if (delta != 0) SetInt(inner.SizeOffset, inner.Size + delta);
                return delta;
            }

            private int ReadLoadoutMap(Tag tag)
            {
                NeedType(tag, "MapProperty", "StructProperty");
                Require(tag.SecondType == "StructProperty", "Unsupported upgrade selection map value.");
                int p = tag.Start;
                Require(ReadInt(ref p, tag.End) == 0, "Unsupported upgrade selection map removals.");
                int count = ReadInt(ref p, tag.End);
                Require(count >= 0 && count <= (tag.End - p) / 25, "Invalid upgrade selection map count.");
                int delta = 0;
                for (int index = 0; index < count; index++)
                {
                    Skip(ref p, 16, tag.End); // Weapon GUID key.
                    delta += ReadObject(ref p, tag.End, Layout.Selection);
                }
                Require(p == tag.End, "Invalid upgrade selection map size.");
                return delta;
            }

            private int FilterGuids(Tag tag, Kind kind)
            {
                int p = tag.Start;
                int count = StartArray(tag, ref p);
                if (count == 0 && p == tag.End) return 0;
                Tag inner = ReadArrayItemTag(tag, "Guid", ref p);
                Require((long)count * 16 == inner.Size, "Invalid GUID array size for " + tag.Name + ".");
                int removed = 0;
                for (; p < inner.End; p += 16)
                {
                    if (ApproveGuid(tag.Name, kind, p))
                    {
                        edits.Add(new Edit(p, 16, new byte[0]));
                        removed++;
                    }
                }
                if (removed == 0) return 0;
                int delta = -16 * removed;
                SetInt(tag.Start, count - removed);
                SetInt(inner.SizeOffset, inner.Size + delta);
                return delta;
            }

            private void ClearGuid(Tag tag, Kind kind)
            {
                NeedType(tag, "StructProperty", "Guid");
                Require(tag.Size == 16, "Invalid GUID size for " + tag.Name + ".");
                if (ApproveGuid(tag.Name, kind, tag.Start))
                    edits.Add(new Edit(tag.Start, 16, new byte[16]));
            }

            private bool ApproveGuid(string field, Kind kind, int p)
            {
                Identity id = catalog.Find(bytes, p);
                if (id == null) return false;
                Require(id.Kind != Kind.Protected, "Ambiguous native/mod GUID " + id.Text + ". Restore a known-good save.");
                Require(id.Kind == kind && approved.Add(p), "Unexpected Second Overclock identity in " + field + ".");
                int count;
                result.Removed.TryGetValue(field, out count);
                result.Removed[field] = count + 1;
                return true;
            }

            private int StartArray(Tag tag, ref int p)
            {
                NeedType(tag, "ArrayProperty", "StructProperty");
                int count = ReadInt(ref p, tag.End);
                Require(count >= 0, "Invalid array count for " + tag.Name + ".");
                return count;
            }

            private Tag ReadArrayItemTag(Tag tag, string type, ref int p)
            {
                Tag inner = ReadTag(ref p, tag.End);
                Require(inner != null && inner.Name == tag.Name && inner.Index == 0 && inner.End == tag.End,
                    "Invalid array item header for " + tag.Name + ".");
                NeedType(inner, "StructProperty", type);
                return inner;
            }

            private static void NeedType(Tag tag, string type, string innerType)
            {
                Require(tag.Type == type && tag.FirstType == innerType, "Unsupported type for " + tag.Name + ".");
            }

            private Tag ReadTag(ref int p, int limit)
            {
                string name = ReadString(ref p, limit);
                if (name == "None") return null;
                Require(name.Length > 0, "Missing property name.");
                string type = ReadString(ref p, limit);
                int sizeOffset = p;
                int size = ReadInt(ref p, limit);
                int index = ReadInt(ref p, limit);
                Require(size >= 0 && index >= 0, "Invalid tag for " + name + ".");
                string first = null, second = null;
                switch (type)
                {
                    case "StructProperty":
                        first = ReadString(ref p, limit);
                        Skip(ref p, 16, limit); // UScriptStruct GUID.
                        break;
                    case "MapProperty":
                        first = ReadString(ref p, limit);
                        second = ReadString(ref p, limit);
                        break;
                    case "ArrayProperty": case "SetProperty": case "ByteProperty": case "EnumProperty":
                        first = ReadString(ref p, limit);
                        break;
                    case "BoolProperty":
                        ReadFlag(ref p, limit);
                        Require(size == 0, "Invalid boolean tag.");
                        break;
                    case "Int8Property": case "Int16Property": case "IntProperty": case "Int64Property":
                    case "UInt16Property": case "UInt32Property": case "UInt64Property":
                    case "FloatProperty": case "DoubleProperty": case "NameProperty": case "StrProperty":
                    case "TextProperty": case "ObjectProperty": case "SoftObjectProperty": case "SoftClassProperty":
                    case "ClassProperty": case "InterfaceProperty": case "WeakObjectProperty": case "LazyObjectProperty":
                    case "DelegateProperty": case "MulticastDelegateProperty":
                    case "MulticastInlineDelegateProperty": case "MulticastSparseDelegateProperty":
                        break;
                    default: throw new InvalidDataException("Unsupported Unreal property type " + type + ".");
                }
                if (ReadFlag(ref p, limit) == 1) Skip(ref p, 16, limit); // Optional property GUID.
                Require(size <= limit - p, "Truncated property " + name + ".");
                return new Tag { Name = name, Type = type, FirstType = first, SecondType = second,
                    SizeOffset = sizeOffset, Index = index, Start = p, End = p + size };
            }

            private int ReadFlag(ref int p, int limit)
            {
                int start = p;
                Skip(ref p, 1, limit);
                Require(bytes[start] <= 1, "Invalid Unreal tag flag.");
                return bytes[start];
            }

            private int ReadInt(ref int p, int limit)
            {
                int start = p;
                Skip(ref p, 4, limit);
                return Int32At(start);
            }

            private int Int32At(int p) { return BitConverter.ToInt32(bytes, p); }

            private string ReadString(ref int p, int limit)
            {
                int length = ReadInt(ref p, limit);
                if (length == 0) return String.Empty;
                Require(length >= -4096 && length <= 4096, "Invalid Unreal tag string length.");
                int start = p;
                int unit = length < 0 ? 2 : 1;
                int size = Math.Abs(length) * unit;
                Skip(ref p, size, limit);
                for (int byteIndex = p - unit; byteIndex < p; byteIndex++)
                    Require(bytes[byteIndex] == 0, "Unterminated Unreal tag string.");
                if (unit == 1)
                {
                    for (int byteIndex = start; byteIndex < p - unit; byteIndex++)
                        Require(bytes[byteIndex] < 128, "Unsupported Unreal tag string.");
                }
                string value = (unit == 2 ? Encoding.Unicode : Encoding.ASCII).GetString(bytes, start, size - unit);
                Require(value.Length > 0 && value.All(c => c >= 32 && c <= 126),
                    "Unsupported Unreal tag string.");
                return value;
            }

            private static void Skip(ref int p, int length, int limit)
            {
                Require(length >= 0 && length <= limit - p, "Truncated Unreal save data.");
                p += length;
            }

            private void SetInt(int p, int value)
            {
                edits.Add(new Edit(p, 4, BitConverter.GetBytes(value)));
            }
        }

        private static void Require(bool condition, string message)
        {
            if (!condition) throw new InvalidDataException(message);
        }

        private static byte[] ReadSave(string path)
        {
            using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                Require(stream.Length <= MaxFileBytes, "Save exceeds the supported 64 MiB size.");
                var reader = new BinaryReader(stream);
                int length = (int)stream.Length;
                byte[] data = reader.ReadBytes(length);
                Require(data.Length == length, "Save changed while it was read.");
                return data;
            }
        }

        public static CleanupResult Preview(string path, string catalogPath)
        {
            Require(BitConverter.IsLittleEndian, "Requires a little-endian Windows system.");
            var catalog = new Catalog(catalogPath);
            byte[] original = ReadSave(path);
            List<Edit> edits;
            CleanupResult report = new Parser(original, catalog).Plan(out edits);
            if (edits.Count == 0) return report;
            byte[] next;
            using (var output = new MemoryStream(original.Length))
            {
                int source = 0;
                foreach (Edit edit in edits.OrderBy(item => item.Position))
                {
                    Require(edit.Position >= source, "Overlapping cleanup edits.");
                    output.Write(original, source, edit.Position - source);
                    output.Write(edit.Replacement, 0, edit.Replacement.Length);
                    source = edit.Position + edit.Length;
                }
                output.Write(original, source, original.Length - source);
                next = output.ToArray();
            }
            List<Edit> secondPass;
            CleanupResult verification = new Parser(next, catalog).Plan(out secondPass);
            Require(verification.Total == 0 && secondPass.Count == 0, "Cleaned save failed verification.");
            var result = new CleanupResult(next) { Changelist = report.Changelist };
            foreach (var count in report.Removed) result.Removed.Add(count.Key, count.Value);
            return result;
        }

        public static void WriteNew(CleanupResult result, string path)
        {
            WriteNew(result, path, false);
        }

        public static void WriteNew(CleanupResult result, string path, bool createRecoveryFolder)
        {
            Require(result.Total > 0, "No supported Second Overclock changes were found.");
            path = Path.GetFullPath(path);
            Require(String.Equals(Path.GetExtension(path), ".sav", StringComparison.OrdinalIgnoreCase),
                "The output must end in .sav.");
            var directory = new DirectoryInfo(Path.GetDirectoryName(path));
            for (DirectoryInfo part = directory; part != null; part = part.Parent)
            {
                string name = part.Name.ToUpperInvariant();
                bool safeDirectory = part.Exists ? (part.Attributes & FileAttributes.ReparsePoint) == 0 :
                    createRecoveryFolder && part == directory && name == "SECONDOVERCLOCK-RECOVERY";
                Require(safeDirectory &&
                    name != "SAVEGAMES" && name != "STEAMAPPS" && name != "USERDATA" && name != "WGS",
                    "Choose an existing local folder outside the game and cloud save directories.");
            }
            Require(!File.Exists(path) && !Directory.Exists(path), "The output already exists.");
            if (!directory.Exists) directory.Create();
            string temporary = Path.Combine(directory.FullName, ".second-overclock-" + Guid.NewGuid().ToString("N") + ".tmp");
            bool created = false;
            try
            {
                using (var stream = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    created = true;
                    stream.Write(result.Bytes, 0, result.Bytes.Length);
                    stream.Flush(true);
                }
                Require(ReadSave(temporary).SequenceEqual(result.Bytes), "Output failed byte read-back.");
                File.Move(temporary, path); // Atomic same-directory rename. Never replace an existing file.
                created = false;
            }
            finally
            {
                if (created) File.Delete(temporary);
            }
        }
    }
}
