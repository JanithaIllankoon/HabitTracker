import json, os

app_data = os.environ.get("APPDATA", "C:\\")
db_file = os.path.join(app_data, "HabitTracker", "db.json")

try:
    with open(db_file, "r") as f:
        tasks = json.load(f)

    unique = {}
    for t in tasks:
        key = (t["time"], t["name"])
        if key not in unique:
            unique[key] = t
        else:
            # Prefer the one with rule_id
            if "rule_id" in t:
                unique[key] = t

    with open(db_file, "w") as f:
        json.dump(list(unique.values()), f, indent=4)
    print(f"Deduplicated tasks. Reduced from {len(tasks)} to {len(unique)}.")
except Exception as e:
    print("Error:", e)
