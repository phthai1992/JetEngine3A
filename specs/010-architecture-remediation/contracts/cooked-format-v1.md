# Cooked payload profile v1

Concrete encoding under accepted ADR0016. All integer/scalar fields are explicitly
little endian; C++/SIMD memory is never a wire format. The manifest separately
stores SHA256 of the complete file. ContentKey hashes canonical cook inputs and
is distinct from that integrity digest. A decoder publishes nothing on failure.

The 96-byte header is: magic `JETCOOK1` (8 bytes); schema u32=1; header bytes
u32=96; AssetId (16 UUID bytes in canonical string order); ContentKey (32 bytes);
total file length u64; table offset u64=96; chunk count u32; kind u32 (1 mesh,
2 texture, 3 material); reserved u64=0. IDs are nonzero. Unsupported schema/kind,
nonzero reserved bytes, mismatched ID/key/kind/length or integrity digest reject.

Each 32-byte chunk record is tag u32, count u32, absolute offset u64, length u64,
stride u32, auxiliary u32. Ranges follow the complete header/table, fit the file,
and never overlap. At most 64 chunks are accepted, additionally bounded by input
length and the caller's payload/count/dimension limits before any allocation.

- Mesh: exactly two chunks, tags1/2. Tag1 is count vertices, stride32, auxiliary0:
  eight float32 values position.xyz, normal.xyz, uv.xy. Tag2 is triangle indices,
  stride2 or4, auxiliary0. Length is count*stride; indices are in range and index
  count is a positive multiple of3. Every vertex scalar is finite.
- Texture: metadata chunk tag4/count1/stride32/auxiliary0 contains eight u32:
  width, height, mip count, format1 (RGBA8), colour space0 linear/1 sRGB, then
  three zero reserved values. Subsequent tag3 records are ordered mip0..N-1 in
  auxiliary; count is mip height and stride is explicit row bytes, at least
  mipWidth*4. Length equals rowBytes*height. Dimensions/counts are checked before
  multiplication. Partial mip chains from level0 are allowed; holes are not.
- Material: one tag5/count1/stride0/auxiliary0 chunk. It contains layout key u64,
  variant u32, texture count u32, shader-variant key (32 bytes), then texture UUIDs.
  Variant/layout1 is unlit vertex colour with zero textures. Variant/layout2 is
  unlit textured with exactly one nonzero texture ID. Unknown layouts reject.

`CookedPayloadView` borrows immutable input storage and remains valid only while
that storage is retained. Validation uses a bounded stack chunk table, not
untrusted-sized allocations. Byte-source requests likewise retain a bounded
source-owned chunk until explicit terminal acknowledgement/release; Poll does
not transfer allocation ownership or expose native stream/mount values. General
request caching/residency is a later contribution after the two real consumers.
