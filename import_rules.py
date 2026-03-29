'''
If you have 100 habits, adding them manually through UI is a waste of time. 
This script helps you to inject the habits directly into my HabitTracker!
'''

import json
import uuid
import os

raw_tasks = { 
    "EVERY_DAY": [
        ("05:00", "Wake Up", "STR"), # --- Add ---
    ],
    "EVERY_MONDAY_TUESDAY_SATURDAY": [
        ("06:30", "Study Session #01", "INT"),
    ]
}

# Change according to Raw Tasks Sun=0 to 6
day_map_rev = {
    "EVERY_DAY": [0,1,2,3,4,5,6],
    "EVERY_MONDAY_TUESDAY_SATURDAY": [1,2,6],
    "EVERY_WEDNESDAY": [3], 
    "EVERY_THURSDAY": [4],
    "EVERY_FRIDAY": [5],
    "EVERY_SUNDAY": [0],
    "WORKOUT_DAYS": [1,2,4,6]
}


rules = []
for k, v in raw_tasks.items():
    days = day_map_rev[k]
    for item in v:
        tstr = item[0]
        tname = item[1]
        category = item[2] if len(item) > 2 else "STR"
        rules.append({
            "id": "rule_" + str(uuid.uuid4())[:8],
            "name": tname,
            "time": tstr,
            "days": days,
            "category": category
        })

app_data = os.environ.get("APPDATA", "C:\\")
tracker_dir = os.path.join(app_data, "HabitTracker")
os.makedirs(tracker_dir, exist_ok=True)
rules_file = os.path.join(tracker_dir, "rules.json")
db_file = os.path.join(tracker_dir, "db.json")

with open(rules_file, "w") as f:
    json.dump(rules, f, indent=4)

print(f"Generated {len(rules)} Routine Elements inside {rules_file}.")

with open(db_file, "w") as f:
    json.dump([], f, indent=4)

print(f"Reset history by clearing {db_file}.")