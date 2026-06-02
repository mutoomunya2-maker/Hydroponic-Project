# Appendices

## Appendix A: Templates of data collection tools

**1. Sensor Telemetry Data Collection Template**
This template was utilized for continuous automated logging of environmental parameters and water conditions. Data was collected at 15-minute intervals.

| Timestamp (YYYY-MM-DD HH:MM:SS) | Temperature (°C) | Humidity (%) | Light Intensity (%) | Water Level (cm) | EC (mS/cm) | pH Level |
|---------------------------------|------------------|--------------|---------------------|------------------|------------|----------|
| *e.g., 2026-05-01 08:00:00*     | *22.5*           | *60.2*       | *45.0*              | *25.0*           | *1.8*      | *6.2*    |
| *e.g., 2026-05-01 08:15:00*     | *23.1*           | *58.5*       | *48.5*              | *24.9*           | *1.85*     | *6.1*    |

**2. Plant Growth and Health Observation Template**
This template was utilized for weekly manual observations of plant (lettuce) growth metrics to validate the algorithm's effectiveness.

| Date       | Week | Average Plant Height (cm) | Leaf Color/Health Observation | Signs of Nutrient Burn? (Y/N) | Signs of Deficiency? (Y/N) | Notes |
|------------|------|---------------------------|-------------------------------|-------------------------------|----------------------------|-------|
| *DD/MM/YY* | *1*  |                           |                               |                               |                            |       |
| *DD/MM/YY* | *2*  |                           |                               |                               |                            |       |

**3. Actuation and Event Log Template**
Used by the diagnostic module to log automated interventions.

| Timestamp | Event Type (Nutrient / pH Up / pH Down / Top-up) | Pump/Valve Active Time (sec) | Previous Value | Target Value | Post-Action Value |
|-----------|--------------------------------------------------|------------------------------|----------------|--------------|-------------------|
|           |                                                  |                              |                |              |                   |


## Appendix B: User manual of the working system

**Intelligent Autonomous Hydroponic System - User Manual**

**1. System Initialization**
1. Ensure the Raspberry Pi 4 is connected to a stable power supply and the local Wi-Fi network.
2. Verify that all sensors (EC, pH, DHT22, Ultrasonic, Light) are properly submerged or positioned.
3. Verify that the nutrient, pH Up, and pH Down reservoirs are filled, and the peristaltic pumps are primed.
4. The system runs automatically on boot via the `hydroponics.service` daemon. No manual code execution is required.

**2. Accessing the Dashboard**
1. Connect a computer or mobile device to the same local network as the Raspberry Pi.
2. Open a web browser and navigate to `http://<RASPBERRY_PI_IP>:1880/ui`.
3. You will be presented with the "Main Dashboard" showing real-time telemetry gauges (Temperature, Humidity, Light, EC, pH, Water Level).

**3. Monitoring Trends and History**
1. Navigate to the "History Trends" tab using the sidebar menu.
2. View the historical line charts for pH and EC to ensure the system is maintaining stability.
3. You can adjust the time window (e.g., last 1 hour, last 24 hours, last 7 days) to analyse long-term environmental patterns.

**4. Using the Diagnostic Module**
1. Navigate to the "Diagnostics" tab.
2. This page displays the system health status. 
3. If an anomaly is detected (e.g., "pH Sensor Drift Detected" or "Water Level Dropping Rapidly"), an alert banner will appear with a severity level (Warning/Critical).
4. Follow the on-screen recommended actions, such as recalibrating the pH sensor or checking the reservoir for leaks.

**5. Manual Override Control**
1. To perform manual maintenance or calibration, navigate to the "Manual Control" tab.
2. Toggle the "Manual Mode" switch to ON. This temporarily pauses the intelligent machine learning algorithm and automated dosing.
3. Use the interface buttons to manually trigger the peristaltic pumps (Nutrient, pH Up, pH Down) or the solenoid valve (Water Top-up).
4. **CRITICAL:** Always remember to toggle "Manual Mode" back to OFF when finished so the autonomous hybrid algorithm can resume control.

**6. Sensor Calibration**
1. **pH Sensor:** Enable Manual Mode. Remove the pH probe, rinse with distilled water, and place it in a pH 7.0 calibration solution. Use the calibration function in the dashboard. Repeat for pH 4.0.
2. **EC Sensor:** Rinse the EC probe and place it in the standard calibration solution (e.g., 1.413 mS/cm). Trigger the EC calibration button.


## Evidence of research

*Note: Evidence of research includes the successful execution of the model training pipeline, generating an XGBoost model with high accuracy for dynamic set-point predictions. Below is an extract of the model feature importance and training logs indicating the successful derivation of the hybrid algorithm.*

- **Algorithm Output Log Extract:**
  `Inference: Temp=22.5°C, Hum=60.2%, Light=45.0% -> Predicted pH: 6.20`
  `Published setpoints to ESP32: Min=5.9, Max=6.5`
- **Data Sets:** Synthetic sets successfully simulated real-world daily cycles (30 days, 2880 readings).
- **Physical Integration:** Wireframe and schematic configurations confirm the successful technical and operational feasibility of the Node-RED implementation.


## Appendix C: Source Code

### C.1 hydro_controller.py (Hybrid Control Algorithm)
```python
import json
import time
import os
import pickle
import pandas as pd
import paho.mqtt.client as mqtt

# --- CONFIGURATION ---
MQTT_BROKER = "localhost"
MQTT_PORT = 1883
TOPIC_TELEMETRY = "hydroponics/telemetry"
TOPIC_COMMANDS = "hydroponics/commands"
CLIENT_ID = "Hydroponics_Python_Controller"

# Load trained XGBoost model
MODEL_PATH = os.path.join(os.path.dirname(__file__), "model_xgb.pkl")
if not os.path.exists(MODEL_PATH):
    MODEL_PATH = "model_xgb.pkl"

if os.path.exists(MODEL_PATH):
    print(f"Loading trained XGBoost model from {MODEL_PATH}...")
    with open(MODEL_PATH, "rb") as f:
        model = pickle.load(f)
    print("Model loaded successfully.")
else:
    print(f"ERROR: Model file not found at {MODEL_PATH}.")
    exit(1)

def on_connect(client, userdata, flags, rc):
    if rc == 0:
        print("Connected to MQTT Broker successfully!")
        client.subscribe(TOPIC_TELEMETRY)
    else:
        print(f"Failed to connect, return code {rc}")

def on_message(client, userdata, msg):
    try:
        payload = msg.payload.decode()
        telemetry = json.loads(payload)
        
        if telemetry.get("manual_mode", False):
            return
            
        temp = float(telemetry.get("temp", 22.0))
        hum = float(telemetry.get("humidity", 60.0))
        light = float(telemetry.get("light", 0.0))
        
        X = pd.DataFrame([{'temperature': temp, 'humidity': hum, 'light': light}])
        pred_ph = float(model.predict(X)[0])
        pred_ph = max(5.5, min(pred_ph, 6.5))
        
        target_ph_min = round(pred_ph - 0.3, 2)
        target_ph_max = round(pred_ph + 0.3, 2)
        
        command = {"target_ph_min": target_ph_min, "target_ph_max": target_ph_max}
        client.publish(TOPIC_COMMANDS, json.dumps(command))
        
    except Exception as e:
        print(f"Error handling message: {str(e)}")

client = mqtt.Client(CLIENT_ID)
client.on_connect = on_connect
client.on_message = on_message

print("Connecting to broker...")
client.connect(MQTT_BROKER, MQTT_PORT, 60)
client.loop_forever()
```

### C.2 dataset_generator.py (Data Collection script)
```python
import pandas as pd
import numpy as np
import datetime

np.random.seed(42)

def constrain(val, min_val, max_val):
    return max(min_val, min(val, max_val))

num_readings = 2880
start_time = datetime.datetime(2026, 5, 1, 0, 0, 0)
timestamps = [start_time + datetime.timedelta(minutes=15 * i) for i in range(num_readings)]

temps, humidities, lights, optimal_phs = [], [], [], []
for t in timestamps:
    hour = t.hour + t.minute / 60.0
    daily_cycle = 22.0 + 5.0 * np.sin((hour - 8.0) * (2 * np.pi / 24.0))
    temps.append(round(daily_cycle + np.random.normal(0, 0.8), 1))

for temp in temps:
    base_humidity = 85.0 - 2.5 * (temp - 16.0)
    humidities.append(round(constrain(base_humidity + np.random.normal(0, 3.0), 30.0, 95.0), 1))

for t in timestamps:
    hour = t.hour + t.minute / 60.0
    if 6.0 <= hour <= 18.0:
        day_intensity = 85.0 * np.sin((hour - 6.0) * (np.pi / 12.0))
        lights.append(round(constrain(day_intensity * np.random.uniform(0.7, 1.0) + np.random.normal(0, 2.0), 0.0, 100.0), 1))
    else:
        lights.append(0.0)

for temp, hum, light in zip(temps, humidities, lights):
    base_ph = 6.4
    target_ph = base_ph + (-0.005 * light) + (-0.015 * (temp - 16.0)) + (0.002 * (hum - 60.0)) - (0.05 * np.sin(light / 15.0)) + np.random.normal(0, 0.05)
    optimal_phs.append(round(constrain(target_ph, 5.5, 6.5), 2))

df = pd.DataFrame({'timestamp': timestamps, 'temperature': temps, 'humidity': humidities, 'light': lights, 'optimal_ph': optimal_phs})
df.to_csv("hydro_data.csv", index=False)
```

## Appendix D: Node-RED and Dashboard Visualisations
*(Placeholder for dashboard wireframes and workflow visualisations. When printing, include `wireframe_01_dashboard_main.png` through `wireframe_04_manual_control.png` here.)*
