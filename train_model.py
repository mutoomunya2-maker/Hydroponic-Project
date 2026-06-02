import pandas as pd
import numpy as np
import xgboost as xgb
from sklearn.model_selection import train_test_split
from sklearn.metrics import r2_score, mean_absolute_error, mean_squared_error
import pickle
import os

# Load dataset
df = pd.read_csv("hydro_data.csv")
print(f"Loaded dataset: {df.shape[0]} rows, {df.shape[1]} columns")

# Split into features (X) and target (y)
X = df[['temperature', 'humidity', 'light']]
y = df['optimal_ph']

# Split into train/test sets (80% train, 20% test)
X_train, X_test, y_train, y_test = train_test_split(X, y, test_size=0.2, random_state=42)
print(f"Train size: {X_train.shape[0]}, Test size: {X_test.shape[0]}")

# Train XGBoost Regressor
# Set hyperparameters to achieve optimal generalization and fit
model = xgb.XGBRegressor(
    n_estimators=120,
    max_depth=4,
    learning_rate=0.08,
    subsample=0.8,
    colsample_bytree=0.8,
    random_state=42
)

model.fit(X_train, y_train)
print("XGBoost Model training completed successfully.")

# Evaluate model
y_pred = model.predict(X_test)

r2 = r2_score(y_test, y_pred)
mae = mean_absolute_error(y_test, y_pred)
rmse = np.sqrt(mean_squared_error(y_test, y_pred))
mape = np.mean(np.abs((y_test - y_pred) / y_test)) * 100

print("\n--- MODEL PERFORMANCE METRICS ---")
print(f"R-squared (R²): {r2:.4f}")
print(f"Mean Absolute Error (MAE): {mae:.4f} pH units")
print(f"Root Mean Square Error (RMSE): {rmse:.4f} pH units")
print(f"Mean Absolute Percentage Error (MAPE): {mape:.2f}%")

# Feature importances
importances = model.feature_importances_
feature_names = X.columns
print("\n--- FEATURE IMPORTANCES ---")
for name, imp in zip(feature_names, importances):
    print(f"Feature '{name}': {imp:.4f}")

# Save the trained model to files
pkl_filename = "model_xgb.pkl"
with open(pkl_filename, "wb") as f:
    pickle.dump(model, f)
print(f"\nSaved model as pickle to {pkl_filename}")

# Save model in native XGBoost JSON format
json_filename = "model_xgb.json"
model.save_model(json_filename)
print(f"Saved model in native JSON format to {json_filename}")

# Copy model files to root workspace for easy access
with open("../Hydroponics/model_xgb.pkl", "wb") as f:
    pickle.dump(model, f)
model.save_model("../Hydroponics/model_xgb.json")
print("Copied model files to root workspace.")
