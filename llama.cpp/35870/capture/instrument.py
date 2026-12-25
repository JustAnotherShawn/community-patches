"""Add timing hooks to a fresh disposable b13368 tree, never to a user's checkout."""


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError("Unexpected source near " + old[:55])
    return source.replace(old, new)


def instrument(source):
    # Scope each substitution to one function in the pinned source.
    begin = source.index("static void ggml_compute_forward_flash_attn_ext_f16_one_chunk(")
    end = source.index("static void ggml_compute_forward_flash_attn_ext_tiled(", begin)
    part = source[begin:end]
    part = once(part, "            partial[0] = M;", """            auto & span = lanes[ith].spans[ir];
            span.offset = offset_bytes(partial, params->wdata);
            span.writing = stamp();
            partial[0] = M;""")
    store = "memcpy(partial + 2, VKQ32, DV * sizeof(float));"
    part = once(part, store, store + "\n            span.written = stamp();")
    source = source[:begin] + part + source[end:]
    call = "                ggml_compute_forward_flash_attn_ext_f16_one_chunk(\n"
    source = once(source, call, """                GGML_ASSERT(nth <= 8 && neq2 == 16 && DV == 128);
                auto & rec = lanes[ith];
                rec.first = ic_start;
                rec.limit = ic_end;
                rec.scratch = ith * (DK + 2*DV + CACHE_LINE_SIZE_F32) * sizeof(float);
                rec.spans[q_head].begin = stamp();
""" + call)
    source = once(source, """        ggml_barrier(params->threadpool);
        ggml_flash_attn_ext_reduce_partials(params, dst, nth, chunk_size);""",
                  """        lanes[ith].arrival = stamp();
        ggml_barrier(params->threadpool);
        lanes[ith].release = stamp();
        ggml_flash_attn_ext_reduce_partials(params, dst, nth, chunk_size);
        lanes[ith].finish = stamp();""")
    begin = source.index("static void ggml_compute_forward_cross_entropy_loss_f32(")
    end = source.index("void ggml_compute_forward_cross_entropy_loss(", begin)
    part = source[begin:end]
    loop = "    for (int64_t i1 = ir0; i1 < ir1; ++i1) {"
    part = once(part, loop, """    GGML_ASSERT(nth <= 8 && nc == 128 && nr == 64);
    auto & lane = lanes[ith];
    auto & span = lane.spans[0];
    lane.first = ir0;
    lane.limit = ir1;
    lane.scratch = offset_bytes(st, params->wdata);
    span.begin = stamp();
""" + loop)
    slot = "sums[ith*sums_stride_f32]" if "sums_stride_f32" in part else "sums[ith]"
    store = "    " + slot + " = sum_thread;"
    part = once(part, store, f"""    lane.sent = sum_thread;
    span.offset = offset_bytes(&{slot}, params->wdata);
    span.writing = stamp();
{store}""")
    part = once(part, "    ggml_barrier(params->threadpool);",
                """    span.written = stamp();
    lane.arrival = stamp();
    ggml_barrier(params->threadpool);
    lane.release = stamp();""")
    part = once(part, "\n}\n", "\n    lane.finish = stamp();\n}\n")
    return '#include "events.hpp"\n' + source[:begin] + part + source[end:]
