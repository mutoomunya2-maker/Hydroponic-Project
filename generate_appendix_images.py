import os
from PIL import Image, ImageDraw, ImageFont

def render_text_to_images(text, output_prefix, font_size=16, margin=40, max_height=2000):
    # Try to use a monospace font, fallback to default
    try:
        font = ImageFont.truetype("consola.ttf", font_size)
    except IOError:
        try:
            font = ImageFont.truetype("cour.ttf", font_size)
        except IOError:
            font = ImageFont.load_default()

    lines = text.split('\n')
    
    # Calculate line height
    dummy_img = Image.new('RGB', (10, 10))
    dummy_draw = ImageDraw.Draw(dummy_img)
    try:
        # Using getbbox if available (Pillow >= 8.0)
        line_height = dummy_draw.textbbox((0,0), "A", font=font)[3] - dummy_draw.textbbox((0,0), "A", font=font)[1] + 4
    except AttributeError:
        # Fallback for older Pillow
        line_height = dummy_draw.textsize("A", font=font)[1] + 4

    # Calculate max lines per page
    max_lines_per_page = (max_height - 2 * margin) // line_height
    
    page = 1
    for i in range(0, len(lines), max_lines_per_page):
        page_lines = lines[i:i + max_lines_per_page]
        
        # Find width of the longest line to set image width
        max_width = 800
        for line in page_lines:
            try:
                w = dummy_draw.textbbox((0,0), line, font=font)[2] - dummy_draw.textbbox((0,0), line, font=font)[0]
            except AttributeError:
                w = dummy_draw.textsize(line, font=font)[0]
            if w + 2 * margin > max_width:
                max_width = w + 2 * margin

        img_height = len(page_lines) * line_height + 2 * margin
        
        # Create a white image
        img = Image.new('RGB', (max_width, img_height), color=(255, 255, 255))
        draw = ImageDraw.Draw(img)
        
        # Draw lines
        y = margin
        for line in page_lines:
            draw.text((margin, y), line, font=font, fill=(0, 0, 0))
            y += line_height
            
        output_file = f"{output_prefix}_page{page}.png"
        img.save(output_file)
        print(f"Saved {output_file}")
        page += 1

files_to_render = [
    ("Appendix_A_hydro_controller.py", "hydro_controller.py"),
    ("Appendix_A_train_model.py", "train_model.py"),
    ("Appendix_A_dataset_generator.py", "dataset_generator.py"),
    ("Appendix_B_hydroponics_service", "hydroponics.service"),
]

if not os.path.exists("appendix_images"):
    os.makedirs("appendix_images")

for prefix, filepath in files_to_render:
    if os.path.exists(filepath):
        with open(filepath, 'r', encoding='utf-8') as f:
            content = f.read()
        
        title = f"--- {filepath} ---\n\n"
        full_content = title + content
        output_path = os.path.join("appendix_images", prefix)
        render_text_to_images(full_content, output_path)
    else:
        print(f"File not found: {filepath}")

print("Appendix image generation complete.")
