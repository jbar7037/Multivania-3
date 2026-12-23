import sys
from PIL import Image
Image.open(sys.argv[1]).resize((512, 480), 0).save(sys.argv[2])
