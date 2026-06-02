import json
import time
import os
import pickle
import pandas as pd
import xgboost as xgb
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
    # Try parent or current working directory
    MODEL_PATH = "model_xgb.pkl"

if os.path.exists(MODEL_PATH):
    print(f"Loading trained XGBoost model from {MODEL_PATH}...")
    with open(MODEL_PATH, "rb") as f:
        model = pickle.load(f)
    print("Model loaded successfully.")
else:
    print(f"ERROR: Model file not found at {MODEL_PATH}. Run train_model.py first.")
    exit(1)

# Callback when connecting to the MQTT broker
def on_connect(client, userdata, flags, reason_code, properties=None):
    if reason_code == 0:
        print("Connected to MQTT Broker successfully!")
        client.subscribe(TOPIC_TELEMETRY)
        print(f"Subscribed to telemetry topic: {TOPIC_TELEMETRY}")
    else:
        print(f"Failed to connect, return code {reason_code}")

# Callback when a message is received from the broker
def on_message(client, userdata, msg):
    try:
        # Parse telemetry payload
        payload = msg.payload.decode()
        telemetry = json.loads(payload)
        
        # Check if in manual mode
        if telemetry.get("manual_mode", False):
            # Do not calculate or override targets if user has taken manual control
            return
            
        # Extract features
        temp = float(telemetry.get("temp", 22.0))
        hum = float(telemetry.get("humidity", 60.0))
        light = float(telemetry.get("light", 0.0))
        
        # Prepare input DataFrame matching feature names
        X = pd.DataFrame([{
            'temperature': temp,
            'humidity': hum,
            'light': light
        }])
        
        # Perform inference
        pred_ph = float(model.predict(X)[0])
        
        # Apply safety constraints (lettuce optimal range is 5.5 - 6.5)
        pred_ph = max(5.5, min(pred_ph, 6.5))
        
        # Determine target boundaries (±0.3 pH units around the predicted optimum)
        target_ph_min = round(pred_ph - 0.3, 2)
        target_ph_max = round(pred_ph + 0.3, 2)
        
        # Construct command message
        command = {
            "target_ph_min": target_ph_min,
            "target_ph_max": target_ph_max
        }
        
        # Publish commands back to ESP32
        client.publish(TOPIC_COMMANDS, json.dumps(command))
        print(f"Inference: Temp={temp}°C, Hum={hum}%, Light={light}% -> Predicted pH: {pred_ph:.2f}")
        print(f"Published setpoints to ESP32: Min={target_ph_min}, Max={target_ph_max}")
        
    except Exception as e:
        print(f"Error handling message: {str(e)}")

# Initialize MQTT Client
try:
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, CLIENT_ID)
except AttributeError:
    # Fallback for paho-mqtt < 2.0.0
    client = mqtt.Client(CLIENT_ID)
client.on_connect = on_connect
client.on_message = on_message

# Connect to broker
print(f"Connecting to broker at {MQTT_BROKER}:{MQTT_PORT}...")
try:
    client.connect(MQTT_BROKER, MQTT_PORT, 60)
except Exception as e:
    print(f"Connection failed: {str(e)}")
    exit(1)

# Start background loop
print("Starting background listener loop. Press Ctrl+C to exit.")
client.loop_forever()
