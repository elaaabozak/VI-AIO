//! Specialised lowering of the four observed triangle voxelisation kernels.
//! The first six dwords encode a per-permutation identifier. Match the rest
//! of the machine program, not a name supplied by the title.
use super::bitcode::{Attr, Bin, Cast, Term, V, pred};
use super::shader::{Geometry, SLOT_TABLES, Shader, heap_view_slot};
use super::{HostShader, UserData};
use crate::{Container, FourCC, HwStage, NativeProgram, ResourceType, RootType, ShaderError};

fn unsupported() -> ShaderError {
    ShaderError::Unsupported {
        offset: 0,
        what: "unrecognised voxel geometry program or interface",
    }
}

fn variant(code: &[u8]) -> Option<(bool, u8)> {
    // Only ignore payload bits of the two known identifier records.
    if code.len() != 1024
        || !code[..24]
            .chunks_exact(12)
            .all(|record| record[2..4] == [0x80, 0xd5] && record[6] >= 0xfe && record[7] == 3)
    {
        return None;
    }
    let id = code[24..].iter().fold(0xcbf29ce484222325u64, |h, &b| {
        (h ^ u64::from(b)).wrapping_mul(0x100000001b3)
    });
    // Texture coordinates, user-data dword of the level (s19, s20 or s21).
    match id {
        0x8d2b14f202077e8d => Some((true, 11)),
        0x80299449cad131ae => Some((false, 11)),
        0x6559d6651ad9e7ab => Some((true, 13)),
        0x4511433449de678e => Some((true, 12)),
        _ => None,
    }
}

// Read the descriptor through the same list as Lower::table_constants.
// Table byte offset 0x920, row four of the referenced constant buffer.
fn scale(s: &mut Shader) -> [V; 3] {
    let b = s.entry;
    s.user_data = 2;
    let h = s.user_data_handle();
    let zero = s.m.i32(0);
    let params = s.op(
        b,
        "cbufferLoadLegacy.i32",
        Attr::ReadOnly,
        s.t.cbuf_ret,
        59,
        &[h, zero],
    );
    let table = s.m.extract(b, params, 0);
    let level = s.m.extract(b, params, 1);
    let bias = s.m.i32(0x920);
    let addr = s.m.bin(b, Bin::Add, table, bias);
    let five = s.m.i32(5);
    let idx = s.m.bin(b, Bin::LShr, addr, five);
    let two = s.m.i32(2);
    let byte = s.m.bin(b, Bin::Shl, idx, two);
    let lists = s.root_srv_handle(SLOT_TABLES);
    let r = s.raw_buffer_load_i32(b, lists, byte, 1, 4, true);
    let word = s.m.extract(b, r, 0);
    let heap = s.m.cmp(b, pred::SLT, word, zero);
    let mask = s.m.i32(0x0fff_ffff);
    let clean = s.m.bin(b, Bin::And, word, mask);
    let view = s.m.i32(heap_view_slot());
    let slot = s.m.select(b, heap, view, clean);
    let four = s.m.i32(4);
    let offset = s.m.bin(b, Bin::Shl, word, four);
    let at = s.m.select(b, heap, offset, zero);
    let k = s.m.i32(64);
    let pos = s.m.bin(b, Bin::Add, at, k);
    let cb = s.heap_handle(b, slot, false, false, (11, 0));
    let row = s.raw_buffer_load_i32(b, cb, pos, 15, 4, false);
    // Exact reciprocal of float(1u << (level & 31)).
    let mask = s.m.i32(31);
    let shift = s.m.bin(b, Bin::And, level, mask);
    let exp = s.m.i32(127);
    let exp = s.m.bin(b, Bin::Sub, exp, shift);
    let bits = s.m.i32(23);
    let exp = s.m.bin(b, Bin::Shl, exp, bits);
    let inv = s.m.cast(b, Cast::Bitcast, exp, s.t.f32);
    [0, 1, 2].map(|i| {
        let val = s.m.extract(b, row, i);
        let val = s.m.cast(b, Cast::Bitcast, val, s.t.f32);
        mul(s, val, inv)
    })
}

// v_mul_legacy_f32 returns zero when either operand is zero, even for
// a zero-area triangle whose reciprocal normal length is infinite.
fn mul(s: &mut Shader, x: V, y: V) -> V {
    let b = s.entry;
    let zero = s.m.f32(0);
    let x0 = s.m.cmp(b, pred::OEQ, x, zero);
    let y0 = s.m.cmp(b, pred::OEQ, y, zero);
    let either = s.m.bin(b, Bin::Or, x0, y0);
    let product = s.m.bin(b, Bin::Mul, x, y);
    s.m.select(b, either, zero, product)
}

fn mad(s: &mut Shader, x: V, y: V, z: V) -> V {
    s.op(
        s.entry,
        "tertiary.f32",
        Attr::ReadNone,
        s.t.f32,
        46,
        &[x, y, z],
    )
}

fn normal(s: &mut Shader, p: [[V; 3]; 3]) -> [V; 3] {
    let b = s.entry;
    let [a, d] = [1, 2].map(|v| [0, 1, 2].map(|i| s.m.bin(b, Bin::Sub, p[v][i], p[0][i])));
    let [x, y, z] = [(1, 2), (2, 0), (0, 1)].map(|(i, j)| {
        let product = mul(s, a[j], d[i]);
        let neg_zero = s.m.f32(0x80000000);
        let neg = s.m.bin(b, Bin::Sub, neg_zero, product);
        mad(s, a[i], d[j], neg)
    });
    let yy = s.m.bin(b, Bin::Mul, y, y);
    let xy = mad(s, x, x, yy);
    let len = mad(s, z, z, xy);
    let inv = s.op(b, "unary.f32", Attr::ReadNone, s.t.f32, 25, &[len]);
    [x, y, z].map(|v| mul(s, v, inv))
}

pub(super) fn translate(c: &Container, n: &NativeProgram) -> Result<HostShader, ShaderError> {
    let (uv, level) = variant(&n.code).ok_or_else(unsupported)?;
    let [table, lod] = n.used.as_slice() else {
        return Err(unsupported());
    };
    if table.root != RootType::Table
        || table.kind != ResourceType::Cbv
        || table.table_offset_dwords != 0x248
        || table.user_data != 8
        || lod.root != RootType::Constants
        || lod.user_data != level
        || !n.used.iter().all(|binding| {
            n.layout.iter().any(|root| {
                root.root == binding.root
                    && root.slot == binding.slot
                    && root.user_data == binding.user_data
            })
        })
    {
        return Err(unsupported());
    }
    let mut s = Shader::new(false);
    s.geometry = Some(Geometry { max_vertices: 3 });
    s.inputs = super::signature(c.part(FourCC::ISG1).ok_or_else(unsupported)?.data)?;
    s.outputs = super::signature(c.part(FourCC::OSG1).ok_or_else(unsupported)?.data)?;
    let valid = |sig: &[super::container::SigElement], spec: &[(u8, u8, u8, u32)]| {
        sig.len() == spec.len()
            && sig
                .iter()
                .zip(spec)
                .enumerate()
                .all(|(i, (e, &(kind, comp, cols, index)))| {
                    e.name
                        .eq_ignore_ascii_case(if kind == 3 { "SV_Position" } else { "TEXCOORD" })
                        && e.kind == kind
                        && e.comp == comp
                        && e.cols == cols
                        && e.index == index
                        && e.col == 0
                        && e.row == Some(i as u32)
                        && !e.half
                })
    };
    let mut outputs = vec![(3, 9, 4, 0), (0, 5, 1, 0), (0, 9, 4, 1)];
    if uv {
        outputs.push((0, 9, 2, 2));
    }
    outputs.push((0, 9, 3, 3));
    if !valid(
        &s.inputs,
        &[(3, 9, 4, 0), (0, 9, 2, 0)][..1 + usize::from(uv)],
    ) || !valid(&s.outputs, &outputs)
    {
        return Err(unsupported());
    }
    for e in s.inputs.iter_mut().chain(s.outputs.iter_mut()) {
        e.interp = if e.kind == 3 {
            4
        } else if e.comp == 5 {
            1
        } else {
            2
        };
        e.usage = (1 << e.cols) - 1;
    }
    s.inputs[0].usage = 7;
    let b = s.entry;
    let scales = scale(&mut s);
    let points =
        [0, 1, 2].map(|v| [0, 1, 2].map(|i| super::shader::triangle_input(&mut s, 0, i, v)));
    let norm = normal(&mut s, points);
    let zero = s.m.f32(0);
    let [ax, ay, az] = norm.map(|v| s.op(b, "unary.f32", Attr::ReadNone, s.t.f32, 6, &[v]));
    // Strict comparisons preserve the program's X, Y, Z tie order.
    let y = s.m.cmp(b, pred::OGT, ay, ax);
    let xy = s.m.select(b, y, ay, ax);
    let z = s.m.cmp(b, pred::OGT, az, xy);
    let [sx, sy, sz] = [0, 1, 2].map(|i| {
        let positive = s.m.cmp(b, pred::OGT, norm[i], zero);
        let yes = s.m.i32(2 * i as u32);
        let no = s.m.i32(2 * i as u32 + 1);
        s.m.select(b, positive, yes, no)
    });
    let side = s.m.select(b, y, sy, sx);
    let side = s.m.select(b, z, sz, side);
    let one = s.m.f32(1f32.to_bits());
    let minus = s.m.f32((-1f32).to_bits());
    let half = s.m.f32(0.5f32.to_bits());
    let stream = s.m.i8(0);
    for v in 0..3 {
        let [px, py, pz] = [0, 1, 2].map(|i| mul(&mut s, points[v][i], scales[i]));
        let coords = [(pz, px, px), (py, pz, py), (px, py, pz)].map(|(cx, cy, cz)| {
            let val = s.m.select(b, y, cy, cx);
            let val = s.m.select(b, z, cz, val);
            let lo = s.op(b, "binary.f32", Attr::ReadNone, s.t.f32, 35, &[val, minus]);
            s.op(b, "binary.f32", Attr::ReadNone, s.t.f32, 36, &[lo, one])
        });
        let depth = mad(&mut s, coords[2], half, half);
        let pos = [coords[0], coords[1], depth, one];
        let bounds = [minus, minus, one, one];
        let tex = if uv {
            [0, 1].map(|col| super::shader::triangle_input(&mut s, 1, col, v as u32))
        } else {
            [zero; 2]
        };
        for id in 0..s.outputs.len() {
            let values: &[V] = match id {
                0 => &pos,
                1 => std::slice::from_ref(&side),
                2 => &bounds,
                3 if uv => &tex,
                _ => &norm,
            };
            for (col, &value) in values.iter().enumerate() {
                let args = [s.m.i32(id as u32), s.m.i32(0), s.m.i8(col as u8), value];
                let op = if id == 1 {
                    "storeOutput.i32"
                } else {
                    "storeOutput.f32"
                };
                s.op(b, op, Attr::NoUnwind, s.t.void, 5, &args);
            }
        }
        s.op(b, "emitStream", Attr::NoUnwind, s.t.void, 97, &[stream]);
    }
    s.op(b, "cutStream", Attr::NoUnwind, s.t.void, 98, &[stream]);
    s.m.terminate(b, Term::Ret);
    Ok(HostShader {
        stage: HwStage::Gs,
        dxil: s.finish(),
        user_data: vec![
            UserData {
                index: 0,
                slot: table.slot,
                root: RootType::Table,
                dword: 0,
            },
            UserData {
                index: 1,
                slot: lod.slot,
                root: RootType::Constants,
                dword: 0,
            },
        ],
        root_srvs: vec![SLOT_TABLES],
        constant_reads: vec![(table.slot, table.table_offset_dwords, 80, 0)],
        samplers: vec![],
        static_samplers: vec![],
        root_cbvs: vec![],
        root_uavs: vec![],
        root_indexed_views: vec![],
        half_views: vec![],
        half_accesses: 0,
        slot_views: vec![],
        lds_meetings: [0; 2],
    })
}
