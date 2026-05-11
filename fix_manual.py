with open('samboo_lift_manual.html', 'r', encoding='utf-8') as f:
    content = f.read()

# 2번 엑셀 범위 수정
content = content.replace(
    '<tr><td>2</td><td>엑셀(sec)</td><td>0.5~5.0</td><td>0.5s</td>',
    '<tr><td>2</td><td>엑셀(sec)</td><td>0.1~5.0</td><td>0.1s</td>'
)

# 3번 디셀 범위 수정
content = content.replace(
    '<tr><td>3</td><td>디셀(sec)</td><td>0.5~5.0</td><td>0.5s</td>',
    '<tr><td>3</td><td>디셀(sec)</td><td>0.1~5.0</td><td>0.1s</td>'
)

# 4번 Expo 범위 수정
content = content.replace(
    '<tr><td>4</td><td>Expo</td><td>1.0~4.0</td>',
    '<tr><td>4</td><td>Expo</td><td>0.1~4.0</td>'
)

# 12번 후진비율 다음에 13~15번 추가
old = '      <tr><td>12</td><td>후진비율(%)</td><td>10~100</td><td>5%</td><td>80%</td><td>후진 방향 최대 속도 제한 비율</td></tr>\n    </tbody>'
new = (
    '      <tr><td>12</td><td>후진비율(%)</td><td>10~100</td><td>5%</td><td>80%</td><td>후진 방향 최대 속도 제한 비율</td></tr>\n'
    '      <tr><td>13</td><td>리미터오프셋(%)</td><td>0~100</td><td>5%</td><td>0%</td><td>속도 리미터 노브의 하한 오프셋. 노브 최솟값에서도 이 비율만큼 속도를 확보</td></tr>\n'
    '      <tr><td>14</td><td>충전경고전압(V)</td><td>22.0~25.0</td><td>0.1V</td><td>23.6V</td><td>배터리 전압이 이 값 이하로 내려가면 CODE:01 저전압 알람 발생</td></tr>\n'
    '      <tr><td>15</td><td>저전압경보(sec)</td><td>10~120</td><td>10s</td><td>10s</td><td>부팅 후 이 시간이 지나기 전까지 저전압 알람을 억제 (초기 안정화 시간)</td></tr>\n'
    '    </tbody>'
)
content = content.replace(old, new)

# 11장 기본값에 3개 항목 추가
old2 = '    <div class="spec-item"><div class="spec-key">Expo 계수</div><div class="spec-val">1.0 (선형)</div></div>\n  </div>'
new2 = (
    '    <div class="spec-item"><div class="spec-key">Expo 계수</div><div class="spec-val">1.0 (선형)</div></div>\n'
    '    <div class="spec-item"><div class="spec-key">리미터 오프셋</div><div class="spec-val">0%</div></div>\n'
    '    <div class="spec-item"><div class="spec-key">충전경고전압</div><div class="spec-val">23.6V</div></div>\n'
    '    <div class="spec-item"><div class="spec-key">저전압경보 지연</div><div class="spec-val">10초</div></div>\n'
    '  </div>'
)
content = content.replace(old2, new2)

with open('samboo_lift_manual.html', 'w', encoding='utf-8') as f:
    f.write(content)

print('완료')
