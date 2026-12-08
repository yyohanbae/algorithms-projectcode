# 플레이리스트 셔플 알고리즘 비교

곡 n개의 재생 순서를 정하는 세 가지 알고리즘(단순 랜덤, Fisher-Yates, 가중치 랜덤)을
같은 조건에서 실행해 속도, 메모리, 균등성, 재등장 간격을 비교합니다.

## 파일
- `algorithm-projectcode.c`: 전체 코드(단일 파일)

## 컴파일
```
cc -std=c17 -O2 -o algorithm-projectcode.out algorithm-projectcode.c
```
gcc 14.2.0, Debian(GitHub Codespaces)에서 확인했습니다.

## 실행
```
./algorithm-projectcode.out          # demo와 perm을 차례로 실행
./algorithm-projectcode.out demo     # 곡 8개 셔플 예시
./algorithm-projectcode.out perm     # Fisher-Yates 순열 균등성 카이제곱 검정
./algorithm-projectcode.out quality  # 균등성, 재등장 간격 (CSV 출력, 몇 초)
./algorithm-projectcode.out time     # 실행 시간 (CSV 출력, 1분 안팎)
```

## 입력 데이터
외부 입력 파일은 없습니다. 프로그램이 곡 번호 0 ~ n-1을 직접 만들어 사용합니다.
난수 생성기(xorshift64*)의 시드는 42로 고정이라, `demo`, `perm`, `quality`는
다시 실행해도 결과가 같습니다. `time`만 실행할 때마다 조금씩 달라집니다.

## 확인용 결과
`quality`의 첫 줄은 다음과 같습니다.
```
n,algorithm,trials,missing_pct,count_std,immediate_repeat_pct,short_gap_pct
10,naive,20000,34.8830,0.9261,9.9373,9.7386
```
`perm`은 카이제곱 22.06 (기준값 35.17)로 "통과"가 나옵니다.
