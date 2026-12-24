import re
s = open(r'src\data_stats.h', encoding='utf-8').read()
names = re.findall(r'"(Enemy[A-Za-z]+)"', s)
u = sorted(set(names))
print(len(u))
print(u)
