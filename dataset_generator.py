import pandas as pd
import numpy as np
import datetime

# Seed for reproducibility
np.random.seed(42)

def constrain(val, min_val, max_val):
    return max(min_val, min(val, max_val))

# Generate 30 days of data at 15-minute intervals
# 30 days * 24 hours * 4 readings/hour = 2880 readings
num_readings = 2880
start_time = datetime.datetime(2026, 5, 1, 0, 0, 0)
timestamps = [start_time + datetime.timedelta(minutes=15 * i) for i in range(num_readings)]

# Simulate temperature (°C) - daily cycle + random fluctuations
# Mean of 22°C, dipping to 16°C at night and rising to 28°C during mid-day
temps = []
for t in timestamps:
    hour = t.hour + t.minute / 60.0
    daily_cycle = 22.0 + 5.0 * np.sin((hour - 8.0) * (2 * np.pi / 24.0))
    noise = np.random.normal(0, 0.8)
    temps.append(round(daily_cycle + noise, 1))

# Simulate humidity (%) - inversely correlated with temperature
humidities = []
for temp in temps:
    base_humidity = 85.0 - 2.5 * (temp - 16.0)
    noise = np.random.normal(0, 3.0)
    humidities.append(round(constrain(base_humidity + noise, 30.0, 95.0), 1))

# Simulate light intensity (%) from TMT600 analog sensor
# 0% at night, peaks up to 90% during day depending on cloud cover (noise)
lights = []
for t in timestamps:
    hour = t.hour + t.minute / 60.0
    if 6.0 <= hour <= 18.0:
        # Daylight hours (6 AM to 6 PM)
        day_intensity = 85.0 * np.sin((hour - 6.0) * (np.pi / 12.0))
        # Add random cloud cover/noise
        cloud_factor = np.random.uniform(0.7, 1.0)
        noise = np.random.normal(0, 2.0)
        lights.append(round(constrain(day_intensity * cloud_factor + noise, 0.0, 100.0), 1))
    else:
        # Night
        lights.append(0.0)

# Calculate optimal pH targets based on plant physiology
# Base pH is 6.0.
# High light and higher temp drive transpiration and nutrient uptake.
# To maximize uptake under high light/temp, optimal pH shifts slightly down (acidic) to 5.7.
# In low light/cooler conditions, optimal pH sits higher at 6.2 - 6.3.
optimal_phs = []
for temp, hum, light in zip(temps, humidities, lights):
    # Non-linear relationship mimicking physiological requirements
    base_ph = 6.4
    # Decrease pH by up to 0.5 under high light
    light_effect = -0.005 * light
    # Decrease pH by up to 0.2 under high temperatures
    temp_effect = -0.015 * (temp - 16.0)
    # Minor adjustment for humidity
    hum_effect = 0.002 * (hum - 60.0)
    
    # Introduce physiological non-linearity
    non_linear_term = -0.05 * np.sin(light / 15.0)
    
    # Gaussian noise representing small biological fluctuations
    noise = np.random.normal(0, 0.05)
    
    target_ph = base_ph + light_effect + temp_effect + hum_effect + non_linear_term + noise
    optimal_phs.append(round(constrain(target_ph, 5.5, 6.5), 2))

# Create DataFrame
df = pd.DataFrame({
    'timestamp': timestamps,
    'temperature': temps,
    'humidity': humidities,
    'light': lights,
    'optimal_ph': optimal_phs
})

# Save to CSV
output_path = "hydro_data.csv"
df.to_csv(output_path, index=False)
print(f"Generated {num_readings} rows of training data and saved to {output_path}")

# Also copy to root workspace folder
df.to_csv("../Hydroponics/hydro_data.csv", index=False)
print("Copied hydro_data.csv to root workspace.")
