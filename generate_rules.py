import json
import uuid
import os
import re

filepath = r"---file---" # Create a .txt file including all your Habits and add its path here

with open(filepath, "r", encoding="utf-8") as f:
    lines = f.read().splitlines()

rules = []

current_section = None
for line in lines:
    line = line.strip()
    if not line: continue
    
    if line.startswith("GENERAL GOALS FOR EVERYDAY"):
        current_section = "GENERAL"
        continue
    elif line.startswith("EVERY "):
        current_section = line.split("-->")[0].strip()
        continue
    
    if current_section == "GENERAL":
        # Parsing: "1. Ate healthy"
        parts = line.split(". ", 1)
        if len(parts) == 2:
            name = parts[1].strip()
            # General rule: everyday, time 00:00, is_general = true
            rules.append({
                "id": "rule_" + str(uuid.uuid4())[:8],
                "name": name,
                "time": "00:00",
                "days": [0,1,2,3,4,5,6],
                "is_general": True
            })
    elif current_section and current_section.startswith("EVERY "):
        # Parsing: "06:00 Wake Up"
        parts = line.split(" ", 1)
        if len(parts) == 2:
            time_str = parts[0].strip()
            rest = parts[1].strip()
            
            # Check for optional category tag: [STR], [INT], [WIS] --> [STR] is default
            category = "STR"
            cat_match = re.match(r'\[(STR|INT|WIS)\]\s*(.*)', rest)
            if cat_match:
                category = cat_match.group(1)
                name = cat_match.group(2)
            else:
                name = rest
            
            # map days
            # EVERY MONDAY & TUESDAY --> [1, 2]
            day_map = {
                "MONDAY": 1, "TUESDAY": 2, "WEDNESDAY": 3,
                "THURSDAY": 4, "FRIDAY": 5, "SATURDAY": 6, "SUNDAY": 0
            }
            
            days_applicable = []
            for d_name, d_idx in day_map.items():
                if d_name in current_section:
                    days_applicable.append(d_idx)
            
            if "EVERYDAY" in current_section.replace("EVERY DAY", "EVERYDAY"):
                days_applicable = [0,1,2,3,4,5,6]
                
            rules.append({
                "id": "rule_" + str(uuid.uuid4())[:8],
                "name": name,
                "time": time_str,
                "days": days_applicable,
                "category": category
            })

app_data = os.environ.get("APPDATA", "C:\\")
tracker_dir = os.path.join(app_data, "HabitTracker")
os.makedirs(tracker_dir, exist_ok=True)
rules_file = os.path.join(tracker_dir, "rules.json")
db_file = os.path.join(tracker_dir, "db.json")

with open(rules_file, "w", encoding="utf-8") as f:
    json.dump(rules, f, indent=4)

print(f"Generated {len(rules)} Routine Elements inside {rules_file}.")

with open(db_file, "w", encoding="utf-8") as f:
    json.dump([], f, indent=4)

print(f"Reset history by clearing {db_file}.")