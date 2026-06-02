import sys
import pickle
import os
import json
import xgboost as xgb
import pandas as pd

def main():
    # Usage: python predict.py <temp> <humidity> <light>
    # If no args are provided, read from stdin (JSON string)
    
    # Path to model file
    model_path = os.path.join(os.path.dirname(__file__), "model_xgb.pkl")
    
    if not os.path.exists(model_path):
        print(json.dumps({"error": f"Model file not found at {model_path}"}))
        sys.exit(1)
        
    try:
        with open(model_path, "rb") as f:
            model = pickle.load(f)
    except Exception as e:
        print(json.dumps({"error": f"Failed to load model: {str(e)}"}))
        sys.exit(1)
        
    temp, hum, light = 22.0, 60.0, 0.0
    
    if len(sys.argv) >= 4:
        try:
            temp = float(sys.argv[1])
            hum = float(sys.argv[2])
            light = float(sys.argv[3])
        except ValueError:
            print(json.dumps({"error": "Arguments must be numbers"}))
            sys.exit(1)
    else:
        # Fallback to stdin JSON parsing
        try:
            line = sys.stdin.readline()
            if line:
                data = json.loads(line)
                temp = float(data.get("temp", 22.0))
                hum = float(data.get("humidity", 60.0))
                light = float(data.get("light", 0.0))
        except Exception as e:
            # If no input or error, use defaults
            pass

    # Create input DataFrame (XGBoost needs feature names that match training)
    X = pd.DataFrame([{
        'temperature': temp,
        'humidity': hum,
        'light': light
    }])
    
    try:
        pred_ph = float(model.predict(X)[0])
        # Constrain prediction to safety range just in case
        pred_ph = max(5.5, min(pred_ph, 6.5))
        
        # Output JSON result
        result = {
            "optimal_ph_mid": round(pred_ph, 2),
            "recommended_ph_min": round(pred_ph - 0.3, 2),
            "recommended_ph_max": round(pred_ph + 0.3, 2),
            "inputs": {
                "temp": temp,
                "humidity": hum,
                "light": light
            }
        }
        print(json.dumps(result))
    except Exception as e:
        print(json.dumps({"error": f"Inference failed: {str(e)}"}))
        sys.exit(1)

if __name__ == "__main__":
    main()
