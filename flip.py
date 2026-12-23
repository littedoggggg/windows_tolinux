import flip_evaluator as flip
import cv2
import numpy as np
import ctypes
import sys
import os

ctypes.windll.user32.SetProcessDPIAware()

def to_flip(img_cv):
    img = cv2.cvtColor(img_cv, cv2.COLOR_BGR2RGB)
    img = img.astype(np.float32) / 255.0
    img = np.transpose(img, (1, 0, 2))
    return img

def to_cv(img_flip):
    img = np.transpose(img_flip, (1, 0, 2))
    img = (img * 255.0).astype(np.uint8) 
    img = cv2.cvtColor(img, cv2.COLOR_RGB2BGR)
    return img

if len(sys.argv) != 3:
    print(f"Usage: {sys.argv[0]} <ref_image> <test_image>")
    sys.exit(1)

ref_path, test_path = sys.argv[1], sys.argv[2]

ref_cv = cv2.imread(ref_path)
test_cv = cv2.imread(test_path)

ref = to_flip(ref_cv)
test = to_flip(test_cv)

flipErrorMap, meanFLIPError, parameters = flip.evaluate(ref, test, "LDR")

print(meanFLIPError)

test_dir = os.path.dirname(test_path)
test_name = os.path.splitext(os.path.basename(test_path))[0]
output_filename = f"{test_name}_error_{meanFLIPError:.6f}.png"
output_path = os.path.join(test_dir, output_filename)

cv2.imwrite(output_path, to_cv(flipErrorMap))
print(f"Saved FLIP error map as {output_path}")
