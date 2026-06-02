import pdfplumber
import os

pdf_path = "../Chikarati Emmanuel Vincent R223795B Capstone 1 An Intelligent hybrid Algorithm for an Autonomous hydroponic system.pdf"
out_path = "dissertation_extracted.txt"

print(f"Checking if PDF exists at {pdf_path}: {os.path.exists(pdf_path)}")

with pdfplumber.open(pdf_path) as pdf:
    full_text = []
    for i, page in enumerate(pdf.pages):
        text = page.extract_text()
        full_text.append(f"--- PAGE {i+1} ---")
        full_text.append(text if text else "[No text found on this page]")
    
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(full_text))

print(f"Extracted text saved to {out_path}")
