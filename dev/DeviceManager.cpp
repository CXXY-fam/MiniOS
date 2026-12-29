#include "DeviceManager.h"
#include <iostream>
#include <algorithm>

namespace minios {

DeviceManager::DeviceManager(IKernelCallbacks* callbacks) : callbacks_(callbacks) {
    DeviceControlBlock printer;
    printer.dev_id = 0;
    printer.name = "Printer-SPOOL";
    printer.type = DEV_SPOOLING;
    printer.spool_capacity = 3;
    devices_.push_back(printer);

    DeviceControlBlock scanner;
    scanner.dev_id = 1;
    scanner.name = "Scanner-EXCL";
    scanner.type = DEV_EXCLUSIVE;
    scanner.spool_capacity = 0;
    devices_.push_back(scanner);

    resources_.resize(MAX_RESOURCES);
    for (int i = 0; i < MAX_RESOURCES; ++i) {
        resources_[i].res_id = i;
        resources_[i].holder_pid = -1;
    }
}

DeviceManager::~DeviceManager() {}

void DeviceManager::PromoteSpoolWaiters(DeviceControlBlock& device) {
    if (device.type != DEV_SPOOLING || device.spool_capacity <= 0) return;
    while (!device.wait_queue.empty() &&
           static_cast<int>(device.spool_buffer.size()) < device.spool_capacity) {
        DeviceJob job = device.wait_queue.front();
        device.wait_queue.pop_front();
        if (job.pid <= 1) continue;
        device.spool_buffer.push_back(job);
        if (callbacks_) callbacks_->OnProcessWakeup(job.pid, true);
    }
}

void DeviceManager::StartNextJob(DeviceControlBlock& device) {
    if (device.active_pid != -1) return;

    if (device.type == DEV_SPOOLING) {
        while (!device.spool_buffer.empty() && device.active_pid == -1) {
            DeviceJob job = device.spool_buffer.front();
            device.spool_buffer.pop_front();
            if (job.pid <= 1) continue;
            device.active_pid = job.pid;
            device.remaining_ticks = job.duration;
        }
        if (device.active_pid == -1) {
            while (!device.wait_queue.empty() && device.active_pid == -1) {
                DeviceJob job = device.wait_queue.front();
                device.wait_queue.pop_front();
                if (job.pid <= 1) continue;
                device.active_pid = job.pid;
                device.remaining_ticks = job.duration;
                if (callbacks_) callbacks_->OnProcessWakeup(job.pid, true);
            }
        }
        PromoteSpoolWaiters(device);
        return;
    }

    while (!device.wait_queue.empty() && device.active_pid == -1) {
        DeviceJob job = device.wait_queue.front();
        device.wait_queue.pop_front();
        if (job.pid <= 1) continue;
        device.active_pid = job.pid;
        device.remaining_ticks = job.duration;
    }
}

void DeviceManager::StepDevices() {
    for (size_t i = 0; i < devices_.size(); ++i) {
        DeviceControlBlock& device = devices_[i];

        // A job started by cleanup is allowed one full tick before timing begins.
        if (device.active_pid == -1) {
            StartNextJob(device);
            continue;
        }

        if (device.remaining_ticks > 0) {
            device.remaining_ticks--;
        }
        if (device.remaining_ticks > 0) continue;

        int done_pid = device.active_pid;
        DeviceType done_type = device.type;
        device.active_pid = -1;
        device.remaining_ticks = 0;

        // Refill the active slot and any freed SPOOLing slot before waking a completed owner.
        StartNextJob(device);
        if (done_type == DEV_EXCLUSIVE && callbacks_ && done_pid > 1) {
            callbacks_->OnProcessWakeup(done_pid, true);
        }
    }
}

bool DeviceManager::RequestDevice(int pid, int dev_id, int duration) {
    if (pid <= 1 || dev_id < 0 || dev_id >= static_cast<int>(devices_.size())) {
        return false;
    }

    DeviceControlBlock& device = devices_[dev_id];
    const int ticks = (duration < 1) ? 1 : duration;

    // Normalize any queued work left by an earlier cancellation before deciding the new path.
    if (device.active_pid == -1) {
        StartNextJob(device);
    }

    if (device.type == DEV_SPOOLING) {
        if (device.active_pid == -1) {
            device.active_pid = pid;
            device.remaining_ticks = ticks;
            return true;
        }
        if (device.spool_capacity > 0 &&
            static_cast<int>(device.spool_buffer.size()) < device.spool_capacity) {
            device.spool_buffer.push_back(DeviceJob(pid, ticks));
            return true;
        }
        device.wait_queue.push_back(DeviceJob(pid, ticks));
        if (callbacks_) callbacks_->OnProcessBlocked(pid, STATE_BLOCKED_DEV);
        return false;
    }

    // Exclusive devices always block the caller until the active job completes.
    if (device.active_pid == -1) {
        device.active_pid = pid;
        device.remaining_ticks = ticks;
    } else {
        device.wait_queue.push_back(DeviceJob(pid, ticks));
    }
    if (callbacks_) callbacks_->OnProcessBlocked(pid, STATE_BLOCKED_DEV);
    return false;
}

bool DeviceManager::AcquireResource(int pid, int res_id) {
    if (pid <= 1 || res_id < 0 || res_id >= static_cast<int>(resources_.size())) {
        return false;
    }

    ResourceLock& resource = resources_[res_id];
    if (resource.holder_pid == -1 || resource.holder_pid == pid) {
        resource.holder_pid = pid;
        return true;
    }

    if (std::find(resource.wait_queue.begin(), resource.wait_queue.end(), pid) ==
        resource.wait_queue.end()) {
        resource.wait_queue.push_back(pid);
        if (callbacks_) callbacks_->OnProcessBlocked(pid, STATE_BLOCKED_DEV);
    }
    return false;
}

bool DeviceManager::ReleaseResource(int pid, int res_id) {
    if (pid <= 1 || res_id < 0 || res_id >= static_cast<int>(resources_.size())) {
        return false;
    }

    ResourceLock& resource = resources_[res_id];
    if (resource.holder_pid != pid) return false;

    resource.wait_queue.remove(pid);
    resource.holder_pid = -1;
    while (!resource.wait_queue.empty()) {
        int next_pid = resource.wait_queue.front();
        resource.wait_queue.pop_front();
        if (next_pid <= 1 || next_pid == pid) continue;
        resource.holder_pid = next_pid;
        if (callbacks_) callbacks_->OnProcessWakeup(next_pid, true);
        break;
    }
    return true;
}

bool DeviceManager::DfsDetectCycle(int node,
                                   const std::map<int, std::vector<int> >& adj,
                                   std::map<int, int>& color,
                                   std::vector<int>& path,
                                   std::vector<int>& cycle_out) const {
    std::map<int, int>::iterator color_it = color.find(node);
    int state = (color_it == color.end()) ? 0 : color_it->second;

    if (state == 1) {
        std::vector<int>::iterator cycle_start = std::find(path.begin(), path.end(), node);
        if (cycle_start != path.end()) {
            cycle_out.assign(cycle_start, path.end());
        } else {
            cycle_out.push_back(node);
        }
        return true;
    }
    if (state == 2) return false;

    color[node] = 1;
    path.push_back(node);

    std::map<int, std::vector<int> >::const_iterator adjacent = adj.find(node);
    if (adjacent != adj.end()) {
        for (size_t i = 0; i < adjacent->second.size(); ++i) {
            int next = adjacent->second[i];
            if (DfsDetectCycle(next, adj, color, path, cycle_out)) return true;
        }
    }

    path.pop_back();
    color[node] = 2;
    return false;
}

bool DeviceManager::DetectDeadlock(std::vector<int>& cycle_out) const {
    cycle_out.clear();

    // Edge waiter -> holder means the waiter depends on the current lock owner.
    std::map<int, std::vector<int> > adj;
    for (size_t i = 0; i < resources_.size(); ++i) {
        const ResourceLock& resource = resources_[i];
        if (resource.holder_pid <= 1) continue;
        std::list<int>::const_iterator waiter = resource.wait_queue.begin();
        for (; waiter != resource.wait_queue.end(); ++waiter) {
            int waiting_pid = *waiter;
            if (waiting_pid <= 1 || waiting_pid == resource.holder_pid) continue;
            std::vector<int>& edges = adj[waiting_pid];
            if (std::find(edges.begin(), edges.end(), resource.holder_pid) == edges.end()) {
                edges.push_back(resource.holder_pid);
            }
            if (adj.find(resource.holder_pid) == adj.end()) {
                adj[resource.holder_pid] = std::vector<int>();
            }
        }
    }

    std::map<int, int> color;
    for (std::map<int, std::vector<int> >::const_iterator it = adj.begin();
         it != adj.end(); ++it) {
        color[it->first] = 0;
    }

    for (std::map<int, std::vector<int> >::const_iterator it = adj.begin();
         it != adj.end(); ++it) {
        if (color[it->first] != 0) continue;
        std::vector<int> path;
        if (DfsDetectCycle(it->first, adj, color, path, cycle_out)) {
            return true;
        }
    }
    return false;
}

void DeviceManager::ReleaseAllForProcess(int pid) {
    if (pid <= 1) return;

    for (size_t i = 0; i < devices_.size(); ++i) {
        DeviceControlBlock& device = devices_[i];
        device.spool_buffer.remove_if(
            [pid](const DeviceJob& job) { return job.pid == pid; });
        device.wait_queue.remove_if(
            [pid](const DeviceJob& job) { return job.pid == pid; });

        if (device.active_pid == pid) {
            device.active_pid = -1;
            device.remaining_ticks = 0;
        }

        if (device.active_pid == -1) {
            StartNextJob(device);
        } else if (device.type == DEV_SPOOLING) {
            PromoteSpoolWaiters(device);
        }
    }

    for (size_t i = 0; i < resources_.size(); ++i) {
        ResourceLock& resource = resources_[i];
        resource.wait_queue.remove(pid);
        if (resource.holder_pid != pid) continue;

        resource.holder_pid = -1;
        while (!resource.wait_queue.empty()) {
            int next_pid = resource.wait_queue.front();
            resource.wait_queue.pop_front();
            if (next_pid <= 1 || next_pid == pid) continue;
            resource.holder_pid = next_pid;
            if (callbacks_) callbacks_->OnProcessWakeup(next_pid, true);
            break;
        }
    }
}


int DeviceManager::CountHeldLocks() const {
    int cnt = 0;
    for (size_t i = 0; i < resources_.size(); ++i) {
        if (resources_[i].holder_pid != -1) cnt++;
    }
    return cnt;
}

bool DeviceManager::HasActiveDevices() const {
    for (size_t i = 0; i < devices_.size(); ++i) {
        if (devices_[i].active_pid != -1 || !devices_[i].spool_buffer.empty() || !devices_[i].wait_queue.empty()) {
            return true;
        }
    }
    return false;
}

void DeviceManager::PrintDeviceSnapshot() const {
    std::cout << "=== Devices & Locks (HeldLocks=" << CountHeldLocks() << ") ===\n";
    for (size_t i = 0; i < devices_.size(); ++i) {
        const DeviceControlBlock& d = devices_[i];
        std::cout << "  Dev[" << d.dev_id << "] " << d.name << " ActivePID=" << d.active_pid
                  << " Rem=" << d.remaining_ticks << " Spool=" << d.spool_buffer.size()
                  << " Wait=" << d.wait_queue.size() << "\n";
    }
}

} // namespace minios
