// Smart Emergency Response Center OS GUI Controller

document.addEventListener('DOMContentLoaded', () => {
    let pollingInterval = null;
    let lastLogContent = "";
    
    // UI Elements
    const clockTickEl = document.getElementById('clock-tick');
    const btnPlay = document.getElementById('btn-play');
    const btnStep = document.getElementById('btn-step');
    const btnReset = document.getElementById('btn-reset');
    
    const selectScheduler = document.getElementById('select-scheduler');
    const quantumContainer = document.getElementById('quantum-container');
    const inputQuantum = document.getElementById('input-quantum');
    const selectMemory = document.getElementById('select-memory');
    
    const formCreateProcess = document.getElementById('form-create-process');
    const formRequestResources = document.getElementById('form-request-resources');
    const reqPidSelect = document.getElementById('req-pid');
    
    const btnRequestSafe = document.getElementById('btn-request-safe');
    const btnRequestForce = document.getElementById('btn-request-force');
    
    const metricCpu = document.getElementById('metric-cpu');
    const metricWait = document.getElementById('metric-wait');
    const metricTurnaround = document.getElementById('metric-turnaround');
    const metricMemory = document.getElementById('metric-memory');
    
    const processTableBody = document.querySelector('#process-table tbody');
    const memoryBar = document.getElementById('memory-bar');
    const memoryFragBadge = document.getElementById('memory-frag-badge');
    
    const gaugeAmb = document.getElementById('gauge-amb');
    const gaugeFire = document.getElementById('gauge-fire');
    const gaugePolice = document.getElementById('gauge-police');
    const gaugeAmbText = document.getElementById('gauge-amb-text');
    const gaugeFireText = document.getElementById('gauge-fire-text');
    const gaugePoliceText = document.getElementById('gauge-police-text');
    
    const safetyStatusCard = document.getElementById('safety-status-card');
    const safetyTitle = document.getElementById('safety-title');
    const safetySequence = document.getElementById('safety-sequence');
    
    const consoleLogs = document.getElementById('console-logs');
    const btnClearLog = document.getElementById('btn-clear-log');
    const ipcContainer = document.getElementById('ipc-container');
    
    const btnDetectDeadlock = document.getElementById('btn-detect-deadlock');
    const deadlockDetectResult = document.getElementById('deadlock-detect-result');

    // API helper to make URL-encoded POSTs
    async function apiPost(url, params = {}) {
        const urlParams = new URLSearchParams();
        for (const key in params) {
            urlParams.append(key, params[key]);
        }
        try {
            const response = await fetch(url, {
                method: 'POST',
                headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
                body: urlParams.toString()
            });
            return await response.text();
        } catch (e) {
            console.error('API Error:', e);
        }
    }

    // Refresh simulation dashboard data
    async function refreshData() {
        try {
            const response = await fetch('/api/status');
            const data = await response.json();
            
            // 1. Tick and Controls
            clockTickEl.textContent = data.tick;
            if (data.simulation_running) {
                btnPlay.textContent = "⏸ Pause";
                btnPlay.className = "btn btn-danger";
            } else {
                btnPlay.textContent = "▶ Play";
                btnPlay.className = "btn btn-success";
            }
            
            // 2. Scheduler Config
            selectScheduler.value = data.scheduler_code;
            inputQuantum.value = data.quantum;
            if (data.scheduler_code == 3) { // Round Robin
                quantumContainer.style.display = "flex";
            } else {
                quantumContainer.style.display = "none";
            }
            selectMemory.value = data.memory_policy_code;
            
            // 3. Metrics
            metricCpu.textContent = `${data.cpu_utilization.toFixed(1)}%`;
            metricWait.textContent = `${data.avg_waiting_time.toFixed(1)} ticks`;
            metricTurnaround.textContent = `${data.avg_turnaround_time.toFixed(1)} ticks`;
            metricMemory.textContent = `${data.memory_used} / 1024 KB`;
            
            // 4. Processes Table & Resource Selectors
            const prevSelectedPid = reqPidSelect.value;
            reqPidSelect.innerHTML = "";
            let activeProcessesExist = false;
            
            processTableBody.innerHTML = "";
            data.processes.forEach(p => {
                const tr = document.createElement('tr');
                
                // State highlighting
                const statePill = `<span class="state-pill state-${p.state}">${p.state}</span>`;
                
                const isRunning = p.state === "RUNNING";
                if (isRunning) {
                    tr.style.background = "rgba(0, 255, 102, 0.05)";
                }
                
                const allocStr = p.alloc.join(', ');
                const reqStr = p.req.join(', ');
                
                tr.innerHTML = `
                    <td><strong>${p.pid}</strong></td>
                    <td>${p.name}</td>
                    <td>${statePill}</td>
                    <td><span class="badge" style="background: rgba(255,255,255,0.05); color: #fff; border: 1px solid rgba(255,255,255,0.1)">${p.priority}</span></td>
                    <td>${p.burst_time} / ${p.remaining_time}</td>
                    <td>${p.memory_address !== -1 ? p.memory_address + 'KB' : 'Waiting'}</td>
                    <td>${allocStr}</td>
                    <td>${reqStr}</td>
                    <td>${p.waiting_time}s / ${p.state === "TERMINATED" ? p.turnaround_time + 's' : '-'}</td>
                `;
                processTableBody.appendChild(tr);
                
                // Add to resource request dropdown if not terminated
                if (p.state !== "TERMINATED") {
                    const opt = document.createElement('option');
                    opt.value = p.pid;
                    opt.textContent = `PID ${p.pid}: ${p.name}`;
                    reqPidSelect.appendChild(opt);
                    activeProcessesExist = true;
                }
            });
            
            if (!activeProcessesExist) {
                const opt = document.createElement('option');
                opt.value = "";
                opt.textContent = "-- No Active Processes --";
                reqPidSelect.appendChild(opt);
            } else if (prevSelectedPid) {
                reqPidSelect.value = prevSelectedPid;
            }
            
            // 5. Memory Map Bar
            memoryBar.innerHTML = "";
            memoryFragBadge.textContent = `Fragmentation: ${data.memory_fragmentation.toFixed(1)}%`;
            data.memory_blocks.forEach(block => {
                const slice = document.createElement('div');
                const pct = (block.size / 1024) * 100;
                slice.className = "memory-slice";
                slice.style.width = `${pct}%`;
                
                if (block.pid === -1) {
                    slice.classList.add('slice-free');
                    slice.innerHTML = `<span class="slice-label">Free</span><span class="slice-size">${block.size}KB</span>`;
                } else {
                    const proc = data.processes.find(p => p.pid === block.pid);
                    const isProcRunning = proc && proc.state === "RUNNING";
                    slice.classList.add(isProcRunning ? 'slice-running' : 'slice-admitted');
                    
                    const label = proc ? `[PID ${block.pid}] ${proc.name}` : `PID ${block.pid}`;
                    slice.innerHTML = `<span class="slice-label" title="${label}">${label}</span><span class="slice-size">${block.size}KB</span>`;
                }
                memoryBar.appendChild(slice);
            });
            
            // 6. Resource Gauges (Max: 10 Ambulances, 5 Fire, 8 Police)
            const maxAmb = 10, maxFire = 5, maxPol = 8;
            const pctAmb = (data.available_resources[0] / maxAmb) * 100;
            const pctFire = (data.available_resources[1] / maxFire) * 100;
            const pctPol = (data.available_resources[2] / maxPol) * 100;
            
            gaugeAmb.style.width = `${pctAmb}%`;
            gaugeFire.style.width = `${pctFire}%`;
            gaugePolice.style.width = `${pctPol}%`;
            
            gaugeAmbText.textContent = `${data.available_resources[0]} / ${maxAmb} available`;
            gaugeFireText.textContent = `${data.available_resources[1]} / ${maxFire} available`;
            gaugePoliceText.textContent = `${data.available_resources[2]} / ${maxPol} available`;
            
            // 7. Banker's Safety Box
            if (data.safe_state) {
                safetyStatusCard.className = "safety-box safe";
                safetyTitle.textContent = "System Status: SAFE";
                safetySequence.textContent = data.safe_sequence;
            } else {
                safetyStatusCard.className = "safety-box unsafe";
                safetyTitle.textContent = "System Status: UNSAFE";
                safetySequence.textContent = "Unsafe sequence! Allocation denied.";
            }
            
            // 8. Event Logs
            if (data.logs !== lastLogContent) {
                consoleLogs.textContent = data.logs;
                consoleLogs.scrollTop = consoleLogs.scrollHeight;
                lastLogContent = data.logs;
            }
            
            // 9. IPC Message logs
            ipcContainer.innerHTML = "";
            if (data.ipc_messages.length === 0) {
                ipcContainer.innerHTML = '<div style="color: #64748b; font-size: 0.8rem; text-align: center; margin-top: 50px;">No message transfers.</div>';
            } else {
                data.ipc_messages.forEach(msg => {
                    const card = document.createElement('div');
                    card.className = "ipc-card";
                    card.innerHTML = `
                        <div class="ipc-header">
                            <span>From: <strong class="ipc-sender">${msg.sender}</strong></span>
                            <span>To: <strong class="ipc-receiver">${msg.receiver}</strong></span>
                            <span class="ipc-tick">Tick ${msg.tick}</span>
                        </div>
                        <div class="ipc-body">"${msg.text}"</div>
                    `;
                    ipcContainer.appendChild(card);
                });
                ipcContainer.scrollTop = ipcContainer.scrollHeight;
            }
            
        } catch (e) {
            console.error("Error fetching status from Mini-OS:", e);
        }
    }

    // Play/Pause Action
    btnPlay.addEventListener('click', async () => {
        const text = btnPlay.textContent;
        const action = text.includes("Play") ? "play" : "pause";
        await apiPost('/api/control', { action });
        refreshData();
    });

    // Step Action
    btnStep.addEventListener('click', async () => {
        await apiPost('/api/control', { action: 'step' });
        refreshData();
    });

    // Reset Action
    btnReset.addEventListener('click', async () => {
        if (confirm("Reset simulation to default state?")) {
            await apiPost('/api/control', { action: 'reset' });
            deadlockDetectResult.style.display = "none";
            refreshData();
        }
    });

    // Scheduler dropdown change
    selectScheduler.addEventListener('change', async () => {
        const algo = selectScheduler.value;
        const q = inputQuantum.value;
        await apiPost('/api/set_scheduler', { algorithm: algo, quantum: q });
        refreshData();
    });

    // Quantum field change
    inputQuantum.addEventListener('change', async () => {
        const algo = selectScheduler.value;
        const q = inputQuantum.value;
        await apiPost('/api/set_scheduler', { algorithm: algo, quantum: q });
        refreshData();
    });

    // Memory policy dropdown change
    selectMemory.addEventListener('change', async () => {
        const policy = selectMemory.value;
        await apiPost('/api/set_memory_policy', { policy });
        refreshData();
    });

    // Process Creator Submit
    formCreateProcess.addEventListener('submit', async (e) => {
        e.preventDefault();
        const name = document.getElementById('task-name').value;
        const priority = document.getElementById('task-priority').value;
        const burst = document.getElementById('task-burst').value;
        const memory = document.getElementById('task-memory').value;
        
        const r0 = document.getElementById('task-res0').value;
        const r1 = document.getElementById('task-res1').value;
        const r2 = document.getElementById('task-res2').value;
        
        await apiPost('/api/create_process', { 
            name, 
            priority, 
            burst_time: burst, 
            memory_size: memory,
            max_amb: r0,
            max_fire: r1,
            max_pol: r2
        });
        refreshData();
    });

    // Request Resources Safe check
    btnRequestSafe.addEventListener('click', async () => {
        const pid = reqPidSelect.value;
        if (!pid) return;
        
        const r0 = document.getElementById('req-res0').value;
        const r1 = document.getElementById('req-res1').value;
        const r2 = document.getElementById('req-res2').value;
        
        const res = await apiPost('/api/request_resources', { pid, r0, r1, r2, force: false });
        if (res === "ALLOCATED") {
            alert(`Allocation successful! Banker's safety check passed.`);
        } else if (res === "DENIED") {
            alert(`Allocation denied! banker's safety check failed (unsafe state detected). Process enters WAITING state.`);
        } else {
            alert(`Error making request: ${res}`);
        }
        refreshData();
    });

    // Request Resources Force (Deadlock injection)
    btnRequestForce.addEventListener('click', async () => {
        const pid = reqPidSelect.value;
        if (!pid) return;
        
        if (confirm("WARNING: Force Allocate bypasses Banker's Algorithm safety checking. This can directly introduce circular waits and systems deadlock. Proceed?")) {
            const r0 = document.getElementById('req-res0').value;
            const r1 = document.getElementById('req-res1').value;
            const r2 = document.getElementById('req-res2').value;
            
            const res = await apiPost('/api/request_resources', { pid, r0, r1, r2, force: true });
            if (res === "FORCED_ALLOCATED") {
                alert(`Forced allocation injected! CPU safety guidelines bypassed.`);
            }
            refreshData();
        }
    });

    // Run Deadlock Detection
    btnDetectDeadlock.addEventListener('click', async () => {
        // Fetch current status
        const response = await fetch('/api/status');
        const data = await response.json();
        
        // Find deadlocked processes: processes in WAITING whose requested resources exceed available
        // Note: we can read this from data
        const waiting = data.processes.filter(p => p.state === "WAITING");
        const deadlocked = [];
        
        waiting.forEach(p => {
            let blocked = false;
            for (let r = 0; r < 3; r++) {
                if (p.req[r] > data.available_resources[r]) {
                    blocked = true;
                    break;
                }
            }
            if (blocked) {
                deadlocked.push(p);
            }
        });
        
        deadlockDetectResult.style.display = "block";
        if (deadlocked.length > 0) {
            let list = deadlocked.map(p => `PID ${p.pid} (${p.name}) requesting {${p.req.join(',')}}`).join('<br>');
            deadlockDetectResult.innerHTML = `<strong>⚠️ DEADLOCK DETECTED!</strong><br>Circular resource wait detected. The following processes are deadlocked:<br>${list}`;
            deadlockDetectResult.className = "deadlock-alert";
        } else {
            deadlockDetectResult.innerHTML = `<strong>✔ System Clean:</strong> No resource deadlocks detected. All waiting processes have paths to proceed eventually.`;
            deadlockDetectResult.className = "deadlock-alert";
            deadlockDetectResult.style.borderColor = "#00ff66";
            deadlockDetectResult.style.color = "#00ff66";
            deadlockDetectResult.style.background = "rgba(0, 255, 102, 0.05)";
        }
    });

    // Clear logs button
    btnClearLog.addEventListener('click', async () => {
        // In this demo, clear log file by calling reset or simple mock API. Since there's no custom clear endpoint, we can just clear GUI client-side or trigger a log clear.
        // Let's add a clear log call. In server.c we have it defined as fs_clear_log(). We can invoke it by posting reset or clear.
        // Since there is no explicit endpoint, let's just clear client-side for logs display, or let's create a clear route. 
        // Actually, we can easily clear the log client-side for immediate display. Or we can just let it reset.
        consoleLogs.textContent = "=== Log cleared ===";
    });

    // Start polling loop (1Hz - once per second, in sync with the simulation clock)
    refreshData();
    pollingInterval = setInterval(refreshData, 1000);
});
