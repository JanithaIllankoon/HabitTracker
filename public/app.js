const API_URL = 'http://localhost:8085/api/tasks';
let tasks = [];
let gameState = null;

// DOM Elements
const tasksList = document.getElementById('tasks-list');
const dateDisplay = document.getElementById('current-date-display');
const modal = document.getElementById('add-modal');

// Init
if (dateDisplay) {
    dateDisplay.textContent = new Date().toLocaleDateString('en-US', { weekday: 'long', month: 'short', day: 'numeric' });
    fetchTasks('today');
    fetchGameState();
    setInterval(updateTimersLive, 5000); // Check timers every 5 seconds
}

async function fetchTasks(filter = 'today') {
    try {
        const res = await fetch(`${API_URL}?filter=${filter}`);
        tasks = await res.json();
        renderTasks();
    } catch (e) {
        console.error("Failed to fetch tasks.", e);
    }
}

async function updateSingleTaskOnServer(task) {
    try {
        await fetch(API_URL, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(task)
        });
    } catch (e) {
        console.error("Failed to save task", e);
    }
}

function openModal() {
    document.getElementById('task-name').value = '';
    const now = new Date();
    document.getElementById('task-date').value = now.toISOString().split('T')[0];
    document.getElementById('task-time').value = now.toTimeString().slice(0,5);
    if(document.getElementById('task-is-general')) document.getElementById('task-is-general').checked = false;
    modal.classList.add('active');
}

function closeModal() {
    modal.classList.remove('active');
}

async function saveTask() {
    const name = document.getElementById('task-name').value;
    const dateStr = document.getElementById('task-date').value;
    const timeStr = document.getElementById('task-time').value;
    const repeat = document.getElementById('task-repeat').value;
    const catEl = document.getElementById('task-category');
    const category = catEl ? catEl.value : 'STR';
    const isGeneral = document.getElementById('task-is-general') ? document.getElementById('task-is-general').checked : false;

    if (!name || !dateStr || !timeStr) return alert("Please fill details");

    const dt = new Date(`${dateStr}T${timeStr}`);
    const timeSecs = Math.floor(dt.getTime() / 1000);

    const newTask = {
        id: Date.now().toString(),
        name,
        time: timeSecs,
        repeat,
        category,
        status: 'pending',
        created_at: Math.floor(Date.now() / 1000)
    };
    if (isGeneral) newTask.is_general = true;

    tasks.push(newTask);
    await updateSingleTaskOnServer(newTask);

    // Auto-create a routine rule if the habit repeats
    if (repeat === 'daily' || repeat === 'weekly') {
        const ruleDays = repeat === 'daily'
            ? [0,1,2,3,4,5,6]
            : [dt.getDay()];
        const rule = {
            id: 'rule_' + Date.now(),
            name,
            time: timeStr,
            days: ruleDays
        };
        if (isGeneral) rule.is_general = true;
        rule.category = category;
        try {
            await fetch('http://localhost:8085/api/rules', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(rule)
            });
        } catch (e) {
            console.error('Failed to auto-create rule', e);
        }
    }

    closeModal();
    await fetchGameState();
    renderTasks();
}

async function updateTaskStatus(id, newStatus) {
    const task = tasks.find(t => t.id === id);
    if (!task) return;
    
    let note = "";
    if (newStatus === 'FAILED') {
        if (!task.is_general) {
            const reason = prompt("Why did you fail this habit?");
            if (reason === null) return;
            note = reason || "No reason provided.";
        }
    } else if (newStatus === 'NEVER_HAPPENED') {
        note = "Never happened as scheduled.";
    }
    
    const card = document.getElementById('task-card-' + id);
    if (card && newStatus === 'completed') {
        card.classList.add('strike-anim');
    }

    // Optimistic UI update
    task.status = newStatus;
    task.note = note;
    renderTasks();
    
    try {
        const res = await fetch('http://localhost:8085/api/habit/check', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ habit_id: id, status: newStatus, note })
        });
        const result = await res.json();
        await fetchGameState();
        
        // Show hit animation after server responds with crit info
        if (newStatus === 'completed' && !task.is_general) {
            const boss = document.getElementById('boss-avatar');
            if (boss) {
                boss.classList.add('shake');
                const hitText = document.createElement('div');
                const dmg = result.damage || 5;
                hitText.innerText = '-' + Math.round(dmg);
                hitText.className = 'floating-hit';
                if (result.is_crit) {
                    hitText.className = 'floating-hit crit-hit';
                    // Flash the screen yellow for crit
                    const flash = document.createElement('div');
                    flash.className = 'crit-flash';
                    document.body.appendChild(flash);
                    setTimeout(() => flash.remove(), 600);
                }
                if(document.getElementById('boss-arena')) document.getElementById('boss-arena').appendChild(hitText);
                setTimeout(() => { boss.classList.remove('shake'); if(hitText.parentNode) hitText.remove(); }, 800);
            }
        }
        
        if (document.getElementById('progressChart')) {
            initChart(); 
        } else if (document.getElementById('logs-list')) {
            initLogs(); 
        }
    } catch (e) {
        console.error("Failed to check habit", e);
    }
}

async function deleteTask(id) {
    if(!confirm("Are you sure you want to delete this habit?")) return;
    try {
        await fetch(`${API_URL}?id=${id}`, {
            method: 'DELETE'
        });
        await fetchGameState();
        if (document.getElementById('progressChart')) {
            initChart(); 
        } else if (document.getElementById('logs-list')) {
            initLogs();
        } else {
            fetchTasks(document.getElementById('current-date-display') ? 'today' : 'all');
        }
    } catch (e) {
        console.error("Failed to delete task", e);
    }
}

// Live timer check without refreshing from server (instant UI feedback)
function updateTimersLive() {
    const nowSecs = Math.floor(Date.now() / 1000);
    const now = new Date();
    const nowStartOfDay = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime() / 1000;
    
    let changed = false;
    tasks.forEach(task => {
        if (task.status === 'pending') {
            const taskDate = new Date(task.time * 1000);
            const taskStartOfDay = new Date(taskDate.getFullYear(), taskDate.getMonth(), taskDate.getDate()).getTime() / 1000;
            if (nowStartOfDay > taskStartOfDay) {
                task.status = 'FAILED';
                task.note = 'Failed to Update the Log';
                changed = true;
                updateSingleTaskOnServer(task); // async push to server
            } else if (!task.is_general && nowSecs >= task.time && !task._was_available) {
                task._was_available = true;
                changed = true;
            } else if (task.is_general && !task._was_available) {
                task._was_available = true;
                changed = true;
            }
        }
    });
    
    // Re-render only if something actually transitioned its visual availability state to stop frontend stuttering/lag
    if (changed) {
        renderTasks();
    }
}

function formatTime(unixSecs) {
    return new Date(unixSecs * 1000).toLocaleTimeString([], {hour: '2-digit', minute:'2-digit'});
}

function updateProgressBar(tasksList) {
    const container = document.getElementById('daily-progress-container');
    if (!container) return;

    if (tasksList.length === 0) {
        container.innerHTML = '';
        return;
    }

    const completed = tasksList.filter(t => t.status === 'completed').length;
    const failed = tasksList.filter(t => t.status === 'FAILED').length;
    const never = tasksList.filter(t => t.status === 'NEVER_HAPPENED').length;
    const total = tasksList.length;
    const pending = total - completed - failed - never;

    const pComp = (completed / total) * 100;
    const pFail = (failed / total) * 100;
    const pNever = (never / total) * 100;
    const pPend = (pending / total) * 100;

    container.innerHTML = `
        <div style="display: flex; justify-content: space-between; font-size: 0.9rem; color: var(--text-main); margin-bottom: 0.75rem; font-weight: 500;">
            <span>📝 ${total} Tasks Total</span>
            <span style="display:flex; gap: 15px;">
                <span style="color: var(--success)">✓ ${completed} Completed</span>
                <span style="color: var(--danger)">✗ ${failed} Failed</span>
                <span style="color: var(--warning)">➖ ${never} Never Happened</span>
            </span>
        </div>
        <div class="progress-bar-container" style="margin-bottom: 0;">
            ${pComp > 0 ? `<div class="progress-segment progress-completed" style="width: ${pComp}%;" title="${completed} Completed">${pComp >= 8 ? Math.round(pComp) + '%' : ''}</div>` : ''}
            ${pFail > 0 ? `<div class="progress-segment progress-failed" style="width: ${pFail}%;" title="${failed} Failed">${pFail >= 8 ? Math.round(pFail) + '%' : ''}</div>` : ''}
            ${pNever > 0 ? `<div class="progress-segment progress-never" style="width: ${pNever}%;" title="${never} Never Happened">${pNever >= 8 ? Math.round(pNever) + '%' : ''}</div>` : ''}
            ${pPend > 0 ? `<div class="progress-segment progress-pending" style="width: ${pPend}%;" title="${pending} Pending">${pPend >= 8 ? Math.round(pPend) + '%' : ''}</div>` : ''}
        </div>
    `;
}

function renderTasks() {
    if (!tasksList) return; 
    
    tasksList.innerHTML = '';
    const generalList = document.getElementById('general-tasks-list');
    if (generalList) generalList.innerHTML = '';
    
    // Sort by time
    const sortedTasks = [...tasks].sort((a,b) => a.time - b.time);
    const now = Math.floor(Date.now() / 1000);

    // Front end strictly blindly renders what server allows according to server-side filter
    if (sortedTasks.length === 0) {
        tasksList.innerHTML = '<p style="color: var(--text-muted)">No tasks scheduled. Create your first habit!</p>';
        return;
    }

    const regularSorted = sortedTasks.filter(t => !t.is_general);
    const generalSorted = sortedTasks.filter(t => t.is_general);

    updateProgressBar(regularSorted);

    if (regularSorted.length === 0) tasksList.innerHTML = '<p style="color: var(--text-muted)">No timed tasks scheduled.</p>';
    if (generalList && generalSorted.length === 0) generalList.innerHTML = '<p style="color: var(--text-muted)">No general goals scheduled.</p>';

    const renderCard = (task, container) => {
        const actionHtml = getActionHtml(task, now);
        const isNever = task.status === 'NEVER_HAPPENED';
        
        let categoryStyle = '';
        if (task.category === 'INT') categoryStyle = 'border-left: 4px solid #a855f7;';
        else if (task.category === 'STR') categoryStyle = 'border-left: 4px solid #ef4444;';
        else if (task.category === 'WIS') categoryStyle = 'border-left: 4px solid #3b82f6;';
        
        const card = document.createElement('div');
        card.id = 'task-card-' + task.id;
        card.className = 'task-card' + (isNever ? ' task-card-never' : '');
        if (categoryStyle) card.style = categoryStyle;
        card.innerHTML = `
            <div class="task-info">
                <h4>${task.name}</h4>
                <div class="task-meta">
                    ${task.is_general ? `<span style="color: var(--primary)">• General Goal</span>` : `<span>${formatTime(task.time)}</span>`}
                    <span style="color: var(--text-muted)">• Expires at Midnight</span>
                    ${(!task.is_general && task.repeat && task.repeat !== 'none') ? `<span style="color: var(--primary)">• ${task.repeat}</span>` : ''}
                </div>
            </div>
            <div class="task-actions" style="display:flex; gap:10px; align-items:center;">
                ${actionHtml}
            </div>
        `;
        container.appendChild(card);
    };

    regularSorted.forEach(t => renderCard(t, tasksList));
    if (generalList) generalSorted.forEach(t => renderCard(t, generalList));
}

function getActionHtml(task, nowSecs) {
    let html = "";
    if (task.status === 'completed') {
        html = `<span class="status-badge badge-completed">COMPLETED</span>`;
    } else if (task.status === 'FAILED') {
        html = `<span class="status-badge badge-failed">FAILED</span>`;
    } else if (task.status === 'NEVER_HAPPENED') {
        html = `<span class="status-badge badge-never">NEVER HAPPENED</span>`;
    } else {
        if (task.is_general || nowSecs >= task.time) {
            html = `
                <button class="btn-success" onclick="updateTaskStatus('${task.id}', 'completed')">Did it ✅</button>
                ${!task.is_general ? `<button class="btn-warning" onclick="updateTaskStatus('${task.id}', 'NEVER_HAPPENED')">Never Happened ➖</button>` : ''}
                <button class="btn-danger" onclick="updateTaskStatus('${task.id}', 'FAILED')">Failed ❌</button>
            `;
        } else {
            html = `<span class="status-badge badge-pending">PENDING (Starts at ${formatTime(task.time)})</span>`;
        }
    }
    
    html += `<button class="btn-text" style="color:var(--danger); margin-left:10px; padding:0.5rem; font-size:1.2rem;" onclick="deleteTask('${task.id}')" title="Delete Habit">🗑️</button>`;
    
    return html;
}

// ---- HISTORY PAGE LOGIC ----
let chartInstance = null;

async function initChart() {
    if (!document.getElementById('progressChart')) return;
    
    const filterSelect = document.getElementById('time-filter');
    const filterValue = filterSelect ? filterSelect.value : 'week';
    
    try {
        const res = await fetch(`${API_URL}?filter=${filterValue}`);
        tasks = await res.json();
        updateChartData();
    } catch (e) {
        console.error(e);
    }
}

// Event hook for dropdown change
async function updateChart() {
    await initChart();
}

function updateChartData() {
    if (!document.getElementById('progressChart')) return;

    // tasks array is already fetched and explicitly filtered by the C++ backend!
    // Filter out general goals so they don't count towards the history stats
    const filteredTasks = tasks.filter(t => !t.is_general);
    
    const completed = filteredTasks.filter(t => t.status === 'completed').length;
    const failed = filteredTasks.filter(t => t.status === 'FAILED').length;

    document.getElementById('stat-total').innerText = filteredTasks.length;
    document.getElementById('stat-completed').innerText = completed;
    document.getElementById('stat-failed').innerText = failed;

    const ctx = document.getElementById('progressChart').getContext('2d');
    
    if (chartInstance) chartInstance.destroy();

    const dateGroups = {};
    filteredTasks.forEach(t => {
        const d = new Date(t.time * 1000).toLocaleDateString();
        if(!dateGroups[d]) dateGroups[d] = { completed: 0, failed: 0, never: 0 };
        if(t.status === 'completed') dateGroups[d].completed++;
        if(t.status === 'FAILED') dateGroups[d].failed++;
        if(t.status === 'NEVER_HAPPENED') dateGroups[d].never++;
    });

    const labels = Object.keys(dateGroups).sort((a,b) => new Date(a) - new Date(b));
    const compData = labels.map(l => dateGroups[l].completed);
    const failData = labels.map(l => dateGroups[l].failed);
    const neverData = labels.map(l => dateGroups[l].never);

    Chart.defaults.color = '#94a3b8';

    chartInstance = new Chart(ctx, {
        type: 'line',
        data: {
            labels: labels,
            datasets: [
                {
                    label: 'Completed',
                    data: compData,
                    borderColor: '#10b981',
                    backgroundColor: 'rgba(16, 185, 129, 0.1)',
                    tension: 0.4,
                    fill: true
                },
                {
                    label: 'Failed',
                    data: failData,
                    borderColor: '#ef4444',
                    backgroundColor: 'rgba(239, 68, 68, 0.1)',
                    tension: 0.4,
                    fill: true
                },
                {
                    label: 'Never Happened',
                    data: neverData,
                    borderColor: '#f59e0b',
                    backgroundColor: 'rgba(245, 158, 11, 0.1)',
                    tension: 0.4,
                    fill: true
                }
            ]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: { legend: { position: 'top' } },
            scales: {
                y: { beginAtZero: true, grid: { color: 'rgba(255,255,255,0.05)' } },
                x: { grid: { color: 'rgba(255,255,255,0.05)' } }
            }
        }
    });
    
    renderGeneralGoalsMatrix(tasks);
}

function renderGeneralGoalsMatrix(allTasks) {
    const matrixContainer = document.getElementById('general-goals-matrix');
    if (!matrixContainer) return;

    const generalTasks = allTasks.filter(t => t.is_general);
    
    // Group by date
    const dateGroups = {};
    const habitNamesSet = new Set();
    
    generalTasks.forEach(t => {
        const d = new Date(t.time * 1000).toLocaleDateString();
        if (!dateGroups[d]) dateGroups[d] = {};
        dateGroups[d][t.name] = t.status;
        habitNamesSet.add(t.name);
    });
    
    const habitNames = Array.from(habitNamesSet).sort();
    const dates = Object.keys(dateGroups).sort((a,b) => new Date(b) - new Date(a)); // Descending dates

    if (habitNames.length === 0 || dates.length === 0) {
        matrixContainer.innerHTML = '<p style="color:var(--text-muted)">No general goals history found for this period.</p>';
        return;
    }

    let html = `<table class="matrix-table" style="width: 100%; border-collapse: collapse; margin-top: 1rem;">
        <thead>
            <tr>
                <th style="padding: 10px; border-bottom: 2px solid rgba(255,255,255,0.1); text-align: left; color: var(--text-main);">Date</th>`;
    
    for (const name of habitNames) {
        html += `<th style="padding: 10px; border-bottom: 2px solid rgba(255,255,255,0.1); text-align: center; color: var(--text-main);">${name}</th>`;
    }
    
    html += `</tr>
        </thead>
        <tbody>`;
        
    for (const d of dates) {
        html += `<tr>
            <td style="padding: 10px; border-bottom: 1px solid rgba(255,255,255,0.05); color: var(--text-muted);">${d}</td>`;
            
        for (const name of habitNames) {
            const status = dateGroups[d][name];
            let icon = '<span style="color: var(--text-muted);">-</span>';
            if (status === 'completed') icon = '<span style="color: var(--success); font-weight: bold; font-size: 1.2em;">✓</span>';
            else if (status === 'FAILED') icon = '<span style="color: var(--danger); font-weight: bold; font-size: 1.2em;">✗</span>';
            else if (status === 'NEVER_HAPPENED') icon = '<span style="color: var(--warning); font-weight: bold;">➖</span>';
            else if (status === 'pending') icon = '<span style="color: var(--text-muted);">...</span>';
            
            html += `<td style="padding: 10px; border-bottom: 1px solid rgba(255,255,255,0.05); text-align: center;">${icon}</td>`;
        }
        
        html += `</tr>`;
    }
    
    html += `</tbody></table>`;
    matrixContainer.innerHTML = html;
}

// ---- LOGS PAGE LOGIC ----
async function initLogs() {
    if (!document.getElementById('logs-list')) return;
    
    const dateInput = document.getElementById('log-date-filter');
    if (!dateInput.value) {
        dateInput.value = new Date().toISOString().split('T')[0];
    }
    
    try {
        const res = await fetch(`${API_URL}?filter=all`);
        const logTasks = await res.json();
        renderLogs(logTasks);
    } catch (e) {
        console.error("Failed to fetch logs.", e);
    }
}

async function updateLogs() {
    await initLogs();
}

function renderLogs(logTasks) {
    const list = document.getElementById('logs-list');
    if (!list) return;
    
    list.innerHTML = '';
    const dateStr = document.getElementById('log-date-filter').value;
    if (!dateStr) return;
    
    const [y,m,d] = dateStr.split('-');
    const dt = new Date(y, m-1, d);
    const startSecs = Math.floor(dt.getTime() / 1000);
    const endSecs = startSecs + 86400;
    
    const filteredTasks = (logTasks || []).filter(t => t.time >= startSecs && t.time < endSecs).sort((a,b) => a.time - b.time);
    const nowSecs = Math.floor(Date.now() / 1000);

    if (filteredTasks.length === 0) {
        list.innerHTML = '<p style="color:var(--text-muted)">No logs found for this date.</p>';
        return;
    }
    
    filteredTasks.forEach(task => {
        const card = document.createElement('div');
        card.className = 'task-card';
        let badge = getActionHtml(task, nowSecs); 
        
        card.innerHTML = `
            <div class="task-info">
                <h4>${task.name}</h4>
                <div class="task-meta">
                    ${task.is_general ? `<span style="color: var(--primary)">• General Goal</span>` : `<span>${formatTime(task.time)}</span>`}
                </div>
                ${task.note ? `<div style="margin-top:10px; padding:10px; background:rgba(255,255,255,0.05); border-left:3px solid var(--danger); border-radius:4px;"><strong>Log:</strong> ${task.note}</div>` : ''}
            </div>
            <div class="task-actions" style="display:flex; gap:10px; align-items:center;">
                ${badge}
            </div>
        `;
        list.appendChild(card);
    });
}

// ---- ROUTINE ENGINE LOGIC ----
let routineRules = [];

async function initRules() {
    try {
        const res = await fetch(`http://localhost:8085/api/rules`);
        routineRules = await res.json();
        renderRules();
    } catch (e) { console.error("Failed to fetch rules", e); }
}

function renderRules() {
    const list = document.getElementById('rules-list');
    if (!list) return;
    list.innerHTML = '';
    
    routineRules.sort((a,b) => a.time.localeCompare(b.time));
    
    routineRules.forEach(rule => {
        const card = document.createElement('div');
        card.className = 'task-card';
        const daysMap = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
        const daysStr = rule.days.map(d => daysMap[d]).join(', ');
        
        card.innerHTML = `
            <div class="task-info">
                <h4>${rule.name}</h4>
                <div class="task-meta">
                    <span>${rule.time}</span>
                    <span style="color: var(--primary)">• ${daysStr}</span>
                </div>
            </div>
            <div class="task-actions" style="display:flex; gap:10px;">
                <button class="btn-primary" style="background:rgba(255,255,255,0.1);" onclick="editRule('${rule.id}')">Edit</button>
                <button class="btn-danger" style="background:transparent; padding:10px;" onclick="deleteRule('${rule.id}')">🗑️</button>
            </div>
        `;
        list.appendChild(card);
    });
}

function openRuleModal() {
    document.getElementById('edit-rule-id').value = '';
    document.getElementById('rule-name').value = '';
    document.getElementById('rule-time').value = '';
    document.querySelectorAll('.day-check').forEach(cb => cb.checked = false);
    if(document.getElementById('rule-is-general')) document.getElementById('rule-is-general').checked = false;
    
    document.getElementById('rule-modal-title').innerText = 'Create Template Rule';
    document.getElementById('rule-modal').style.display = 'flex';
}

function closeRuleModal() {
    document.getElementById('rule-modal').style.display = 'none';
}

function editRule(id) {
    const r = routineRules.find(x => x.id === id);
    if (!r) return;
    
    document.getElementById('edit-rule-id').value = r.id;
    document.getElementById('rule-name').value = r.name;
    document.getElementById('rule-time').value = r.time;
    
    document.querySelectorAll('.day-check').forEach(cb => {
        cb.checked = r.days.includes(parseInt(cb.value));
    });
    if(document.getElementById('rule-is-general')) {
        document.getElementById('rule-is-general').checked = !!r.is_general;
    }
    
    document.getElementById('rule-modal-title').innerText = 'Edit Template Rule';
    document.getElementById('rule-modal').style.display = 'flex';
}

async function saveRule() {
    const id = document.getElementById('edit-rule-id').value || ('rule_' + Date.now());
    const name = document.getElementById('rule-name').value;
    const time = document.getElementById('rule-time').value;
    const days = [];
    document.querySelectorAll('.day-check').forEach(cb => {
        if (cb.checked) days.push(parseInt(cb.value));
    });
    
    if (!name || !time || days.length === 0) return alert("Fill all fields and select at least one day!");
    
    const existingRule = routineRules.find(x => x.id === id);
    const rule = { id, name, time, days };
    
    if (document.getElementById('rule-is-general')) {
        rule.is_general = document.getElementById('rule-is-general').checked;
    } else if (existingRule && existingRule.is_general) {
        rule.is_general = true;
    }
    
    await fetch(`http://localhost:8085/api/rules`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(rule)
    });
    
    // Sync the name change to all tasks generated by this rule
    try {
        const tasksRes = await fetch(`http://localhost:8085/api/tasks?filter=all`);
        const allTasks = await tasksRes.json();
        for (const t of allTasks) {
            if (t.rule_id === rule.id && t.name !== rule.name) {
                t.name = rule.name;
                await fetch(`http://localhost:8085/api/tasks`, {
                    method: 'POST',
                    body: JSON.stringify(t)
                });
            }
        }
    } catch (e) {
        console.error("Failed to sync task names", e);
    }
    
    closeRuleModal();
    initRules();
}

async function deleteRule(id) {
    if(!confirm("Delete this routine entirely? It will stop generating future tasks.")) return;
    await fetch(`http://localhost:8085/api/rules?id=` + id, { method: 'DELETE' });
    initRules();
}

// ==== GAME STATE UI ====
async function fetchGameState() {
    try {
        const res = await fetch('http://localhost:8085/api/game-state');
        gameState = await res.json();
        renderGameState();
    } catch(e) { console.error("Game State fetch failed", e); }
}

function renderGameState() {
    if (!gameState) return;
    
    // Player
    const hp = gameState.player.current_hp;
    const max_hp = gameState.player.max_hp;
    const shields = gameState.player.shields;
    const hearts = gameState.player.hearts;
    const isScarred = gameState.player.damage_multiplier < 1.0;
    
    if (document.getElementById('player-health-bar')) {
        const hpPercent = Math.min(100, Math.max(0, (hp / max_hp) * 100));
        document.getElementById('player-health-bar').style.width = hpPercent + '%';
        document.getElementById('player-hp-text').innerText = `${hp}/${max_hp}`;
        
        let shieldHtml = '';
        const shieldCharge = gameState.player.shield_charge || 0;
        for(let i=0; i<3; i++) {
            if (i < shields) {
                shieldHtml += `<div class="shield-icon" style="width:18px; height:18px; background:#3b82f6; border-radius:50%; box-shadow:0 0 10px #3b82f6;"></div>`;
            } else if (i === shields && shieldCharge > 0.01) {
                const pct = Math.round(shieldCharge * 100);
                shieldHtml += `<div class="shield-icon" style="width:18px; height:18px; border-radius:50%; background: conic-gradient(#3b82f6 ${pct}%, rgba(255,255,255,0.1) ${pct}%); box-shadow:0 0 5px rgba(59,130,246,0.3);"></div>`;
            } else {
                shieldHtml += `<div class="shield-icon" style="width:18px; height:18px; background:rgba(255,255,255,0.1); border-radius:50%;"></div>`;
            }
        }
        document.getElementById('player-shields').innerHTML = shieldHtml;
        
        let heartHtml = '';
        for(let i=0; i<3; i++) {
            if (i < hearts) {
                heartHtml += `<span style="color:#ef4444;">❤️</span>`;
            } else {
                heartHtml += `<span style="color:rgba(255,255,255,0.1); filter:grayscale(100%);">❤️</span>`;
            }
        }
        document.getElementById('player-hearts').innerHTML = heartHtml;
        
        if (hp <= 0) {
            showDeathScreen();
        } else {
            hideDeathScreen();
        }
        
        if (isScarred) {
            document.body.classList.add('scarred');
        } else {
            document.body.classList.remove('scarred');
        }
    }
    
    // Boss
    if (document.getElementById('boss-arena')) {
        const bhp = gameState.boss.current_hp;
        const bmax = gameState.boss.max_hp;
        document.getElementById('boss-level').innerText = `Level: ${gameState.boss.level}`;
        document.getElementById('boss-hp-text').innerText = `${bhp} / ${bmax} HP`;
        const bPercent = bmax > 0 ? Math.min(100, Math.max(0, (bhp / bmax) * 100)) : 0;
        document.getElementById('boss-health-bar').style.width = bPercent + '%';
        
        const avatar = document.getElementById('boss-avatar');
        if (avatar) {
            if (bPercent < 30) {
                avatar.style.filter = "grayscale(100%)";
                avatar.style.boxShadow = "none";
            } else {
                avatar.style.filter = "none";
                avatar.style.boxShadow = "0 0 30px rgba(16, 185, 129, 0.4)";
            }
        }
    }
    
    // Buffs display
    const buffsEl = document.getElementById('player-buffs');
    if (buffsEl) {
        let buffsHtml = '';
        const activeCrit = gameState.player.active_crit_chance || 0;
        const activeEvasion = gameState.player.active_evasion_chance || 0;
        const nextCrit = gameState.player.next_crit_chance || 0;
        const nextEvasion = gameState.player.next_evasion_chance || 0;
        
        if (activeCrit > 0.01) buffsHtml += `<span style="color:#fbbf24; font-size:0.8em; background:rgba(251,191,36,0.15); padding:2px 8px; border-radius:4px;">⚡ Crit ${Math.round(activeCrit*100)}%</span>`;
        if (activeEvasion > 0.01) buffsHtml += `<span style="color:#22d3ee; font-size:0.8em; background:rgba(34,211,238,0.15); padding:2px 8px; border-radius:4px;">💨 Evade ${Math.round(activeEvasion*100)}%</span>`;
        if (nextCrit > 0.01 || nextEvasion > 0.01) {
            buffsHtml += `<span style="color:var(--text-muted); font-size:0.7em; opacity:0.6;">Tomorrow: `;
            if (nextCrit > 0.01) buffsHtml += `⚡${Math.round(nextCrit*100)}% `;
            if (nextEvasion > 0.01) buffsHtml += `💨${Math.round(nextEvasion*100)}%`;
            buffsHtml += `</span>`;
        }
        buffsEl.innerHTML = buffsHtml;
    }
}

function showDeathScreen() {
    let ds = document.getElementById('death-screen');
    if (!ds) {
        ds = document.createElement('div');
        ds.id = 'death-screen';
        ds.style = "position:fixed; top:0; left:0; width:100%; height:100%; background:rgba(100,0,0,0.85); z-index:9999; display:flex; flex-direction:column; justify-content:center; align-items:center; color:#fff; backdrop-filter:blur(10px); transition: opacity 0.5s ease;";
        document.body.appendChild(ds);
    }
    
    if (gameState.player.hearts > 0) {
        ds.innerHTML = `
            <h1 style="font-size:3rem; margin-bottom:10px; color:#fca5a5; text-shadow:0 0 20px #ef4444;">YOU FELL</h1>
            <p style="font-size:1.2rem; margin-bottom:30px; color:#ccc;">The entropy overwhelmed you... but you still have ${gameState.player.hearts} ❤️ left.</p>
            <button class="btn-primary" style="background:#ef4444; font-size:1.5rem; padding:15px 30px; border:none; border-radius:8px; cursor:pointer;" onclick="resurrectPlayer()">Use Heart & Resurrect</button>
        `;
    } else {
        ds.innerHTML = `
            <h1 style="font-size:4rem; margin-bottom:10px; color:#991b1b; text-shadow:0 0 20px #7f1d1d;">GAME OVER</h1>
            <p style="font-size:1.5rem; color:#777;">You have no hearts remaining.</p>
        `;
    }
    ds.style.display = 'flex';
}

function hideDeathScreen() {
    const ds = document.getElementById('death-screen');
    if (ds) ds.style.display = 'none';
}

async function resurrectPlayer() {
    try {
        await fetch('http://localhost:8085/api/player/respawn', { method: 'POST' });
        await fetchGameState();
        hideDeathScreen();
    } catch(e) { console.error(e); }
}
