# ⚡ Simulation-Based Smart Energy Monitoring System

A fully software-based energy monitoring system with:
- **C++ backend** (Crow framework + SQLite)
- **C++ simulator** (simulates AC, Fan, TV appliances)
- **Web frontend** (HTML + CSS + Chart.js)

---

## 📁 Project Structure

```
smart-energy-monitor/
├── backend/
│   ├── main.cpp          ← Crow REST API server
│   ├── database.h        ← SQLite DB class header
│   └── database.cpp      ← SQLite DB class implementation
├── simulation/
│   └── simulator.cpp     ← Appliance simulator (sends HTTP POST)
├── frontend/
│   ├── index.html        ← Dashboard page
│   ├── style.css         ← Dark industrial theme
│   └── script.js         ← Fetch + Chart.js logic
└── README.md
```

---

## ⚙️ Prerequisites

- `g++` with Windows socket support (MinGW-w64 or equivalent)
- No external libraries are required for the backend or simulator
- The backend stores data in a local text file (`backend/energy.db`)

---

## 🔧 Step 1: Compile & Run the Backend

```powershell
cd backend

g++ main.cpp database.cpp -o energy_server.exe -std=c++17 -static -static-libstdc++ -static-libgcc -lws2_32

# Run the server (keep this terminal open)
.\energy_server.exe
```

You should see:
```
[DB] Table 'energy_data' ready.
[INFO] Starting Smart Energy Server on port 8080...
```

---

## 🤖 Step 2: Compile & Run the Simulator

Open a **second terminal**:

```powershell
cd simulation

g++ simulator.cpp -o simulator.exe -std=c++17 -static -static-libstdc++ -static-libgcc -lws2_32

# Run the simulator (leave this terminal running)
.\simulator.exe
```

You should see output like:
```
==================================
  Smart Energy Monitor Simulator
  Sending data to localhost:8080
==================================
[SEND] AC  | 1500W | tick=1
[SEND] Fan | 70W   | tick=1
[SEND] TV  | 120W  | tick=1
...
[TOGGLE] AC is now OFF
...
```

---

## 🌐 Step 3: Open the Frontend

Open the frontend in your browser by opening `frontend/index.html` directly.

If your browser blocks file-based requests, you can serve the frontend locally:

```powershell
cd frontend
python -m http.server 3000
```

Then open `http://localhost:3000` in your browser.

---

## 🧪 Manual API Testing

You can test the backend with `curl`:

```bash
# Add a record manually
curl -X POST http://localhost:8080/add-data \
     -H "Content-Type: application/json" \
     -d '{"appliance": "AC", "power": 1500}'

# Get all records
curl http://localhost:8080/get-data

# Get summary (total energy + cost)
curl http://localhost:8080/summary
```

---

## 📊 How Energy & Cost Are Calculated

| Formula | Value |
|---------|-------|
| Each record = 1 second of usage | |
| Energy (kWh) = Power (W) × 1s ÷ 3,600,000 | |
| Cost (₹) = Total kWh × ₹8 | 1 unit = ₹8 |

Example: AC running for 1 hour = 1500W × 3600s ÷ 3,600,000 = **1.5 kWh = ₹12**

---

## 🔌 Appliances Simulated

| Appliance | Power |
|-----------|-------|
| AC        | 1500W |
| Fan       | 70W   |
| TV        | 120W  |

The simulator toggles each appliance ON/OFF randomly every 5 seconds (30% chance each cycle).

---

## 🛑 Stopping the System

- Press **Ctrl+C** in the simulator terminal to stop data generation
- Press **Ctrl+C** in the backend terminal to stop the server
- The database (`backend/energy.db`) persists data between runs
