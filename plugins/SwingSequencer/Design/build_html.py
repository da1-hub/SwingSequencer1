import base64, os

logo_path = r'C:\Users\thebe\audio-plugin-coder\plugins\SwingSequencer\Assets\logo.png'
template_path = r'C:\Users\thebe\audio-plugin-coder\plugins\SwingSequencer\Design\index_template.html'
output_path = r'C:\Users\thebe\audio-plugin-coder\plugins\SwingSequencer\Design\index.html'

with open(logo_path, 'rb') as f:
    logo_b64 = base64.b64encode(f.read()).decode('ascii')

with open(template_path, 'r', encoding='utf-8') as f:
    template = f.read()

result = template.replace('__LOGO_BASE64__', logo_b64)

with open(output_path, 'w', encoding='utf-8') as f:
    f.write(result)

print(f'Written {len(result)} bytes to {output_path}')
