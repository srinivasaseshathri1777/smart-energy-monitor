/*
 * script.js — Smart Energy Monitor Dashboard
 * Fetches data from C++ backend (localhost:8080)
 * Renders summary cards, power chart, and activity table
 */

// ========================
// CONFIGURATION
// ========================
const BACKEND_URL = "http://localhost:8080";
const AUTO_REFRESH_INTERVAL = 5000; // 5 seconds

// ========================
// CHART SETUP (Chart.js)
// ========================
let powerChart = null;

function initChart() {
  const ctx = document.getElementById("powerChart").getContext("2d");

  powerChart = new Chart(ctx, {
    type: "bar",
    data: {
      labels: [],   // timestamps or appliance names
      datasets: [
        {
          label: "AC (W)",
          data: [],
          backgroundColor: "rgba(59,130,246,0.6)",
          borderColor: "rgba(59,130,246,1)",
          borderWidth: 1,
          borderRadius: 4,
        },
        {
          label: "Fan (W)",
          data: [],
          backgroundColor: "rgba(139,92,246,0.6)",
          borderColor: "rgba(139,92,246,1)",
          borderWidth: 1,
          borderRadius: 4,
        },
        {
          label: "TV (W)",
          data: [],
          backgroundColor: "rgba(245,158,11,0.6)",
          borderColor: "rgba(245,158,11,1)",
          borderWidth: 1,
          borderRadius: 4,
        }
      ]
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      plugins: {
        legend: {
          labels: {
            color: "#8994a8",
            font: { family: "'Space Mono', monospace", size: 11 }
          }
        },
        tooltip: {
          backgroundColor: "#161a22",
          borderColor: "#252b38",
          borderWidth: 1,
          titleColor: "#e8edf5",
          bodyColor: "#8994a8",
          callbacks: {
            label: ctx => ` ${ctx.dataset.label}: ${ctx.raw}W`
          }
        }
      },
      scales: {
        x: {
          stacked: false,
          ticks: { color: "#4a5568", font: { size: 10 }, maxRotation: 45 },
          grid:  { color: "rgba(255,255,255,0.04)" }
        },
        y: {
          stacked: false,
          beginAtZero: true,
          ticks: {
            color: "#4a5568",
            font: { family: "'Space Mono', monospace", size: 10 },
            callback: val => val + "W"
          },
          grid: { color: "rgba(255,255,255,0.04)" }
        }
      }
    }
  });
}

// ========================
// UPDATE CHART
// Builds timeline from last N records
// Groups by appliance across timestamps
// ========================
function updateChart(records) {
  // Take last 30 records (already sorted newest-first by backend, so reverse)
  const recent = [...records].reverse().slice(-30);

  // Extract unique timestamps (short form for display)
  const labels = recent.map(r => {
    const t = r.timestamp;
    // Extract HH:MM:SS from "YYYY-MM-DD HH:MM:SS"
    return t.includes(" ") ? t.split(" ")[1] : t;
  });

  // For each position, find power for each appliance (0 if not present at that tick)
  const acData    = recent.map(r => r.appliance === "AC"  ? r.power : 0);
  const fanData   = recent.map(r => r.appliance === "Fan" ? r.power : 0);
  const tvData    = recent.map(r => r.appliance === "TV"  ? r.power : 0);

  powerChart.data.labels              = labels;
  powerChart.data.datasets[0].data    = acData;
  powerChart.data.datasets[1].data    = fanData;
  powerChart.data.datasets[2].data    = tvData;
  powerChart.update("active");
}

// ========================
// RENDER TABLE
// ========================
function renderTable(records) {
  const tbody = document.getElementById("tableBody");
  document.getElementById("recordCount").textContent =
    records.length + " records";

  if (records.length === 0) {
    tbody.innerHTML = `<tr><td colspan="5" class="empty-state">
      No data yet. Start the simulator!</td></tr>`;
    return;
  }

  // Each record = 1 second = energy in Wh = power/3600
  tbody.innerHTML = records.slice(0, 100).map((r, i) => {
    const energyWh = (r.power / 3600).toFixed(6);
    const chipClass = getChipClass(r.appliance);
    return `
      <tr>
        <td>${r.id}</td>
        <td><span class="chip ${chipClass}">${escapeHtml(r.appliance)}</span></td>
        <td class="power-val">${r.power} W</td>
        <td>${escapeHtml(r.timestamp)}</td>
        <td class="energy-val">${energyWh} Wh</td>
      </tr>`;
  }).join("");
}

// Returns CSS class for appliance chip
function getChipClass(appliance) {
  switch (appliance.toUpperCase()) {
    case "AC":  return "chip-ac";
    case "FAN": return "chip-fan";
    case "TV":  return "chip-tv";
    default:    return "chip-other";
  }
}

// Prevent XSS
function escapeHtml(str) {
  return str.replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;");
}

// ========================
// RENDER SUMMARY CARDS
// ========================
function renderSummary(data) {
  document.getElementById("totalRecords").textContent = data.total_records ?? "—";
  document.getElementById("totalEnergy").textContent =
    (data.total_energy_kwh ?? 0).toFixed(6);
  document.getElementById("totalCost").textContent =
    "₹" + (data.total_cost_inr ?? 0).toFixed(4);
}

// ========================
// SERVER STATUS INDICATOR
// ========================
function setStatus(online) {
  const dot  = document.getElementById("statusDot");
  const text = document.getElementById("statusText");
  dot.className  = "status-dot " + (online ? "online" : "offline");
  text.textContent = online ? "Connected" : "Offline";
}

// ========================
// FETCH FUNCTIONS
// ========================
async function fetchData() {
  const res = await fetch(BACKEND_URL + "/get-data");
  if (!res.ok) throw new Error("GET /get-data failed");
  return await res.json();
}

async function fetchSummary() {
  const res = await fetch(BACKEND_URL + "/summary");
  if (!res.ok) throw new Error("GET /summary failed");
  return await res.json();
}

// ========================
// MAIN REFRESH FUNCTION
// Called on page load, by button, and on interval
// ========================
async function refreshAll() {
  const btn = document.querySelector(".btn-refresh");
  btn.classList.add("spinning");

  try {
    // Fetch data and summary in parallel
    const [records, summary] = await Promise.all([fetchData(), fetchSummary()]);

    setStatus(true);
    renderTable(records);
    updateChart(records);
    renderSummary(summary);

    console.log(`[Dashboard] Refreshed. ${records.length} records loaded.`);
  } catch (err) {
    setStatus(false);
    console.error("[Dashboard] Fetch error:", err.message);

    // Show offline message in table
    document.getElementById("tableBody").innerHTML =
      `<tr><td colspan="5" class="empty-state">
        ⚠ Cannot reach backend at ${BACKEND_URL}<br>
        <small>Make sure the C++ server is running: ./backend/energy_server</small>
      </td></tr>`;

    document.getElementById("totalRecords").textContent = "—";
    document.getElementById("totalEnergy").textContent  = "—";
    document.getElementById("totalCost").textContent    = "—";
  } finally {
    btn.classList.remove("spinning");
  }
}

// ========================
// INITIALIZE ON PAGE LOAD
// ========================
document.addEventListener("DOMContentLoaded", () => {
  initChart();
  refreshAll();

  // Auto-refresh every 5 seconds
  setInterval(refreshAll, AUTO_REFRESH_INTERVAL);

  console.log(`[Dashboard] Auto-refresh every ${AUTO_REFRESH_INTERVAL/1000}s`);
});
