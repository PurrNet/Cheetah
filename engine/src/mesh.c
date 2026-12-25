#include "purr/mesh.h"

#include <stdbool.h>
#include <stddef.h>

#include "purr/net.h"

uint64_t purr_mesh_key(const purr_list vertices, const uint32_t vertex_size, const purr_list indices)
{
    // Counts and sizes first, so two splits of the same bytes are other meshes
    const int32_t vertex_count = purr_list_count(vertices);
    const int32_t index_count = purr_list_count(indices);
    const int64_t shape[3] = {vertex_count, index_count, vertex_size};
    uint64_t h = purr_hash_more(PURR_HASH_START, shape, sizeof shape);
    bool copied;
    if (vertex_count > 0) {
        void *v = purr_list_flatten(vertices, vertex_size, false, &copied);
        h = purr_hash_more(h, v, (size_t)vertex_count * vertex_size);
        purr_list_unflatten(vertices, v, vertex_size, false, copied);
    }
    if (index_count > 0) {
        void *i = purr_list_flatten(indices, sizeof(uint32_t), false, &copied);
        h = purr_hash_more(h, i, (size_t)index_count * sizeof(uint32_t));
        purr_list_unflatten(indices, i, sizeof(uint32_t), false, copied);
    }
    return purr_hash_end(h) | UINT64_C(1) << 63;
}
