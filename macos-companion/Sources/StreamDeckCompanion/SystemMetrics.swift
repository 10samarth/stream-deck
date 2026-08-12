@preconcurrency import Darwin
import Foundation

struct SystemMetrics {
    let cpuPercent: Double
    let ramPercent: Double
}

final class SystemMetricsSampler {
    private struct CpuTicks {
        let active: UInt64
        let total: UInt64
    }

    private var previousCpuTicks: CpuTicks?
    private let totalMemoryBytes: UInt64

    init() {
        var memorySize: UInt64 = 0
        var valueSize = MemoryLayout<UInt64>.size
        if sysctlbyname("hw.memsize", &memorySize, &valueSize, nil, 0) != 0 {
            memorySize = 0
        }
        totalMemoryBytes = memorySize
    }

    func sample() -> SystemMetrics? {
        guard let cpuTicks = readCpuTicks(), let ramPercent = readRamPercent() else {
            return nil
        }

        defer { previousCpuTicks = cpuTicks }
        guard let previousCpuTicks else {
            return nil
        }

        let activeDelta = cpuTicks.active &- previousCpuTicks.active
        let totalDelta = cpuTicks.total &- previousCpuTicks.total
        let cpuPercent = totalDelta > 0
            ? Double(activeDelta) / Double(totalDelta) * 100
            : 0

        return SystemMetrics(
            cpuPercent: min(max(cpuPercent, 0), 100),
            ramPercent: min(max(ramPercent, 0), 100)
        )
    }

    private func readCpuTicks() -> CpuTicks? {
        var cpuCount: natural_t = 0
        var cpuInfo: processor_info_array_t?
        var cpuInfoCount: mach_msg_type_number_t = 0

        let result = host_processor_info(
            mach_host_self(),
            PROCESSOR_CPU_LOAD_INFO,
            &cpuCount,
            &cpuInfo,
            &cpuInfoCount
        )
        guard result == KERN_SUCCESS, let cpuInfo else {
            return nil
        }
        defer {
            vm_deallocate(
                mach_task_self_,
                vm_address_t(UInt(bitPattern: cpuInfo)),
                vm_size_t(cpuInfoCount) * vm_size_t(MemoryLayout<integer_t>.stride)
            )
        }

        var active: UInt64 = 0
        var total: UInt64 = 0
        for cpu in 0..<Int(cpuCount) {
            let offset = cpu * Int(CPU_STATE_MAX)
            let user = UInt64(cpuInfo[offset + Int(CPU_STATE_USER)])
            let system = UInt64(cpuInfo[offset + Int(CPU_STATE_SYSTEM)])
            let nice = UInt64(cpuInfo[offset + Int(CPU_STATE_NICE)])
            let idle = UInt64(cpuInfo[offset + Int(CPU_STATE_IDLE)])
            active += user + system + nice
            total += user + system + nice + idle
        }

        return CpuTicks(active: active, total: total)
    }

    private func readRamPercent() -> Double? {
        guard totalMemoryBytes > 0 else { return nil }

        var statistics = vm_statistics64()
        var count = mach_msg_type_number_t(
            MemoryLayout<vm_statistics64_data_t>.stride /
            MemoryLayout<integer_t>.stride
        )
        let result = withUnsafeMutablePointer(to: &statistics) { pointer in
            pointer.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                host_statistics64(
                    mach_host_self(),
                    HOST_VM_INFO64,
                    $0,
                    &count
                )
            }
        }
        guard result == KERN_SUCCESS else { return nil }

        let internalPages = UInt64(statistics.internal_page_count)
        let purgeablePages = UInt64(statistics.purgeable_count)
        let compressedPages = UInt64(statistics.compressor_page_count)
        let wiredPages = UInt64(statistics.wire_count)
        let usedPages =
            internalPages &- min(internalPages, purgeablePages) +
            compressedPages + wiredPages
        var pageSize: vm_size_t = 0
        guard host_page_size(mach_host_self(), &pageSize) == KERN_SUCCESS else {
            return nil
        }
        let usedBytes = usedPages * UInt64(pageSize)
        return Double(usedBytes) / Double(totalMemoryBytes) * 100
    }
}
