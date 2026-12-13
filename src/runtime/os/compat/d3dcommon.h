#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

enum D3D_PRIMITIVE_TOPOLOGY : uint32_t {
    D3D_PRIMITIVE_TOPOLOGY_UNDEFINED = 0,
    D3D_PRIMITIVE_TOPOLOGY_POINTLIST = 1,
    D3D_PRIMITIVE_TOPOLOGY_LINELIST = 2,
    D3D_PRIMITIVE_TOPOLOGY_LINESTRIP = 3,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST = 4,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP = 5,
};

struct ID3DBlob {
    std::atomic<uint32_t> refs{1};
    std::vector<uint8_t> data;

    explicit ID3DBlob(size_t n = 0) : data(n) {}
    void* GetBufferPointer() { return data.data(); }
    const void* GetBufferPointer() const { return data.data(); }
    size_t GetBufferSize() const { return data.size(); }

    uint32_t AddRef() { return refs.fetch_add(1, std::memory_order_relaxed) + 1; }
    uint32_t Release() {
        uint32_t r = refs.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (r == 0) delete this;
        return r;
    }
};
