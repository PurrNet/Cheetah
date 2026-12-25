// What a value is and holds, as the schema's shapes say: read and written by the package's
// codecs, packed from the objects SendCommand is given, and laid out as the Inspector writes one back.

using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;

namespace Identities.EditorTests
{
    public unsafe class ShapesTests
    {
#pragma warning disable 0649 // Read by their places alone
        struct Order
        {
            public int amount;
            public string note;
        }

        struct Trade
        {
            public int amount;
            public string to;
        }

        struct Turned // Three columns of three doubles
        {
            public double a, b, c, d, e, f, g, h, i;
        }
#pragma warning restore 0649

        static PurrSchema Schema(params PurrSchemaShape[] shapes)
        {
            return new PurrSchema
            {
                types = new[]
                {
                    new PurrSchemaType
                    {
                        name = "Order", kind = "struct", size = 16,
                        fields = new[]
                        {
                            new PurrSchemaField { name = "amount", type = "int", kind = "int", dim = 1, offset = 0, size = 4, shape = 0 },
                            new PurrSchemaField { name = "note", type = "string", kind = "text", offset = 8, size = 8, shape = 1 },
                        },
                    },
                },
                shapes = new[]
                {
                    new PurrSchemaShape { type = "int", kind = "int", dim = 1, size = 4 },
                    new PurrSchemaShape { type = "string", kind = "text", size = 8 },
                    new PurrSchemaShape { type = "Order", kind = "struct", size = 16, @ref = 0 },
                }.Concat(shapes).ToArray(),
            };
        }

        static PurrCodec<T> Codec<T>(PurrSchema schema, int shape)
        {
            var made = PurrCodecs.Make(typeof(T), schema, shape);
            Assert.IsInstanceOf<PurrCodec<T>>(made, $"{schema.shapes[shape].type} is read as {typeof(T)}");
            return (PurrCodec<T>)made;
        }

        static T Again<T>(PurrCodec<T> codec, T value)
        {
            var at = stackalloc byte[codec.Size];
            codec.Write(value, at, new PurrLocalWriter(null), -1);
            var back = codec.Read(at, null, null, default);
            Assert.IsTrue(codec.Same(value, back));
            return back;
        }

        [Test]
        public void ACharacterAnArrayOfALengthAndADoubleMatrixAreRead()
        {
            var schema = Schema(new PurrSchemaShape { type = "char", kind = "char", size = 4 },
                new PurrSchemaShape { type = "double3x3", kind = "doubleMatrix", dim = 3, size = 72 },
                new PurrSchemaShape { type = "int[3]", kind = "array", size = 12, count = 3, item = 0 },
                new PurrSchemaShape { type = "char[2]", kind = "array", size = 8, count = 2, item = 3 });
            Assert.AreEqual('\u0416', Again(Codec<char>(schema, 3), '\u0416'));
            Assert.AreEqual(5.5, Again(Codec<Turned>(schema, 4), new Turned { a = 1, f = 5.5 }).f);
            CollectionAssert.AreEqual(new[] { 7, -8, 9 }, Again(Codec<int[]>(schema, 5), new[] { 7, -8, 9 }));
            CollectionAssert.AreEqual(new[] { 'a', 'b' }, Again(Codec<char[]>(schema, 6), new[] { 'a', 'b' }));
            // A number is one of its kind: no float's bits as an int
            Assert.IsNull(PurrCodecs.Make(typeof(float), schema, 0));
            Assert.IsNull(PurrCodecs.Make(typeof(float[]), schema, 5));
        }

        // What Pack says of `value` as the shape `shape`, and the bytes it wrote
        static string Pack(PurrSchema schema, int shape, object value, out byte[] bytes)
        {
            var is_ = schema.shapes[shape];
            var writer = new PurrLocalWriter(null);
            var at = writer.BeginField((int)is_.size);
            var why = PurrCommandValues.Pack(at, schema, new PurrSchemaField { name = "n", type = is_.type, size = is_.size, shape = shape }, value, writer);
            var packed = writer.Bytes(out var size);
            bytes = new byte[size];
            for (var i = 0; i < bytes.Length; i++) bytes[i] = packed[i];
            return why;
        }

        [Test]
        public void ACommandsValuesAreCheckedAgainstTheirShapes()
        {
            var schema = Schema(new PurrSchemaShape { type = "byte", kind = "byte", dim = 1, size = 1 },
                new PurrSchemaShape { type = "List<Order>", kind = "list", size = 8, item = 2 },
                new PurrSchemaShape { type = "List<int>", kind = "list", size = 8, item = 0 });
            Assert.IsNull(Pack(schema, 0, -3, out var bytes));
            Assert.AreEqual(-3, System.BitConverter.ToInt32(bytes, 0));
            Assert.IsNull(Pack(schema, 0, 4000000000u, out _), "a uint is its bits");
            Assert.AreEqual("is a int, a whole number from -2147483648 to 2147483647, but got 5000000000", Pack(schema, 0, 5000000000L, out _));
            StringAssert.Contains("a whole number", Pack(schema, 0, 2.5f, out _));
            StringAssert.Contains("a whole number from 0 to 255", Pack(schema, 3, 256, out _));
            Assert.AreEqual("needs a value", Pack(schema, 0, null, out _));
            Assert.IsNull(Pack(schema, 5, null, out _), "no list is an empty one");
            StringAssert.Contains("but got a list of Single", Pack(schema, 5, new List<float> { 1 }, out _));

            // A struct with text: its text goes beside it, as any other
            Assert.IsNull(Pack(schema, 2, new Order { amount = 6, note = "urgent" }, out bytes));
            Assert.AreEqual(6, System.BitConverter.ToInt32(bytes, 0));
            Assert.AreEqual(1UL, System.BitConverter.ToUInt64(bytes, 8), "its first entry");
            Assert.AreEqual("urgent", System.Text.Encoding.UTF8.GetString(bytes, bytes.Length - 6, 6));
            Assert.IsNull(Pack(schema, 4, new[] { new Order { amount = 1, note = "a" }, new Order { amount = 2 } }, out _));
            StringAssert.Contains("has no `to`", Pack(schema, 2, new Trade { amount = 6, to = "x" }, out _));
            StringAssert.Contains("has no `to`", Pack(schema, 4, new List<Trade> { new Trade() }, out _));
        }

        [Test]
        public void TheInspectorsTypesAreTheShapes()
        {
            // A map in a list alone, which no field says the size of
            var schema = Schema(new PurrSchemaShape { type = "Map<int, string>", kind = "map", size = 32, item = 0, value = 1 },
                new PurrSchemaShape { type = "List<Map<int, string>>", kind = "list", size = 8, item = 3 },
                new PurrSchemaShape { type = "string[2]", kind = "array", size = 16, count = 2, item = 1 });
            var types = new PurrValueTypes(schema);
            Assert.AreEqual(32, types.At(4).element.size);
            Assert.AreSame(types.At(1), types.At(4).element.value);

            // An array of text: each is an entry of its own
            var v = PurrValue.Zero(types, types.At(5));
            v.items[1].text = "two";
            var bytes = v.Write();
            Assert.AreEqual(0, System.BitConverter.ToInt32(bytes, 0));
            Assert.AreEqual(1, System.BitConverter.ToInt32(bytes, 8));
            Assert.AreEqual(16 + 4 + 8 + 3, bytes.Length);
        }
    }
}
