#!/usr/bin/env python3
import sys
import urllib.request
import urllib.error
import json

def get_canvases(base_url):
    try:
        url = f"{base_url}/api/canvases"
        with urllib.request.urlopen(url) as response:
            return json.loads(response.read().decode())
    except urllib.error.URLError as e:
        print(f"Error connecting to server: {e}")
        sys.exit(1)

def set_active_effect(base_url, canvas_id, effect_index):
    try:
        url = f"{base_url}/api/canvases/{canvas_id}/effects/active/{effect_index}"
        req = urllib.request.Request(url, method="POST")
        with urllib.request.urlopen(req) as response:
            if response.status == 200:
                print(f"Successfully set active effect index to {effect_index}")
            else:
                print(f"Failed with status: {response.status}")
    except urllib.error.HTTPError as e:
        print(f"HTTP Error: {e.code} - {e.read().decode().strip()}")
        sys.exit(1)
    except urllib.error.URLError as e:
        print(f"Error: {e}")
        sys.exit(1)

def main():
    if len(sys.argv) < 3:
        print("Usage: python3 set_effect.py <canvas_id_or_name> <effect_index_or_name> [server_url]")
        print("Example: python3 set_effect.py Cabinets Fireworks")
        print("         python3 set_effect.py 0 2")
        sys.exit(1)

    canvas_arg = sys.argv[1]
    effect_arg = sys.argv[2]
    base_url = sys.argv[3] if len(sys.argv) > 3 else "http://localhost:7777"

    # Normalize url
    if not base_url.startswith("http://") and not base_url.startswith("https://"):
        base_url = "http://" + base_url

    canvases = get_canvases(base_url)

    # 1. Find Canvas
    target_canvas = None
    # Try by ID first
    if canvas_arg.isdigit():
        target_id = int(canvas_arg)
        target_canvas = next((c for c in canvases if c["id"] == target_id), None)
    
    # Try by name if not found
    if not target_canvas:
        target_canvas = next((c for c in canvases if c["name"].lower() == canvas_arg.lower()), None)

    if not target_canvas:
        print(f"Canvas '{canvas_arg}' not found. Available canvases:")
        for c in canvases:
            print(f"  - ID {c['id']}: {c['name']}")
        sys.exit(1)

    canvas_id = target_canvas["id"]
    effects = target_canvas["effectsManager"]["effects"]

    # 2. Find Effect
    target_index = None
    # Try by index first
    if effect_arg.isdigit():
        idx = int(effect_arg)
        if 0 <= idx < len(effects):
            target_index = idx

    # Try by name if not found
    if target_index is None:
        # Match case-insensitively
        for i, eff in enumerate(effects):
            if eff["name"].lower() == effect_arg.lower():
                target_index = i
                break

    if target_index is None:
        print(f"Effect '{effect_arg}' not found for canvas '{target_canvas['name']}'. Available effects:")
        for i, eff in enumerate(effects):
            print(f"  - Index {i}: {eff['name']} ({eff['type']})")
        sys.exit(1)

    print(f"Setting active effect of '{target_canvas['name']}' to '{effects[target_index]['name']}' (index {target_index})...")
    set_active_effect(base_url, canvas_id, target_index)

if __name__ == "__main__":
    main()
