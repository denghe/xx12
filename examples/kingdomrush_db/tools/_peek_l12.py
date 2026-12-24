import re
s = open(r'src\data_levels.h', encoding='utf-8').read()
i = s.find('kL12_campaign_W0_S')
print(s[i:i + 400])
