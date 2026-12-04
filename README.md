# The Hotel DIVINE

<img width="1008" height="579" alt="image" src="https://github.com/user-attachments/assets/39a3b344-346d-4b3d-8962-728d4e811689" />

---

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine%205-0E1128?style=for-the-badge&logo=unrealengine&logoColor=white"/>
  <img src="https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white"/>
  <img src="https://img.shields.io/badge/Git%20LFS-F05032?style=for-the-badge&logo=git&logoColor=white"/>
</p>

<p align="center"><i>호텔 운영 × 심리 공포 — 주인이 사라진 호텔을 지켜내는 1인칭 시뮬레이션 게임</i></p>

<h2>👥 Team SimuVerse</h2>

<table align="center">
  <tr>
    <td align="center" width="180">
      <a href="https://github.com/huggywuggy1289"><img src="https://github.com/huggywuggy1289.png" width="110"/><br/><b>손재윤</b></a><br/>
      <sub>👑 Team Lead</sub><br/><sub>@huggywuggy1289</sub>
    </td>
    <td align="center" width="180">
      <a href="https://github.com/sohyun-cmb"><img src="https://github.com/sohyun-cmb.png" width="110"/><br/><b>강소현</b></a><br/>
      <sub>Game Design · System</sub><br/><sub>@sohyun-cmb</sub>
    </td>
    <td align="center" width="180">
      <a href="https://github.com/gny0922"><img src="https://github.com/gny0922.png" width="110"/><br/><b>고나영</b></a><br/>
      <sub>Guest AI · Restaurant</sub><br/><sub>@gny0922</sub>
    </td>
    <td align="center" width="180">
      <a href="https://github.com/SeoHyeon-MA"><img src="https://github.com/SeoHyeon-MA.png" width="110"/><br/><b>마서현</b></a><br/>
      <sub>Level Design · Cinematic</sub><br/><sub>@SeoHyeon-MA</sub>
    </td>
  </tr>
</table>

---

---

## 🛠 담당 역할

### 👑 손재윤 — Team Lead
- **협업 체계**: GitHub Organization·저장소 구성, Git 컨벤션 문서화, PR Rulesets, CodeRabbit 리뷰 자동화
- **레벨 통합**: 서브레벨 구조 설계, 하루 단위 워크플로 통합으로 게임플레이 뼈대 완성
- **낮**: 청소·상호작용(천 시뮬레이션 이불 C++ 직접 구현), 경영 시스템(자본·정산·평판)
- **밤**: 페이즈 매니저, CCTV 관제, 이상현상 구조 설계 및 공포 연출(추격 인형, 사망 타임루프)

### 🎨 강소현 — Game Design · System
- **기획**: 호텔 운영 × 심리 공포 플레이 흐름, 이상현상·튜토리얼·상호작용 구성
- **청소 카트**: 카트 이동·도구 운반, 상호작용 UI, 쓰레기통 용량·수거·비우기
- **1일차 튜토리얼**: 단계별 퀘스트와 진행 UI, 침대 수면·하루 종료·정산 연동
- **데스크탑·상점**: 프런트 모니터, 객실 관리·상점 UI, 데이터 테이블 기반 구매·환불·배치
- **이상현상·메모**: 조명 깜빡임·정전 복구, 첫날 공포 연출, 메모 해금·읽기 UI

### 🧑‍🍳 고나영 — Guest AI · Restaurant
- **손님 AI**: 스케줄 기반 행동, EQS·블랙보드·비헤이비어 트리, 군중 회피·대기열
- **식당 시스템**: 조식·석식 흐름, 주문 접수·좌석 배정·음식 제공·오주문 반응
- **조리·진열**: 스테이크 조리·빵 굽기·진열 → 주문부터 제공까지 연결
- **밤 손님 이상현상**: 소음·장식품 던지기, 참여 확산·제압·객실 복귀

### 🏨 마서현 — Level Design · Cinematic
- **레벨 제작**: 호텔 초기 맵, 엘리베이터·CCTV실·식당·주방 구성, 가구·조명 배치
- **제작 도구**: 머티리얼 연결 플러그인, 메시→BP 교체 툴(BP Exploder 그룹 복원)
- **낮·식당 운영**: 시리얼 디스펜서·우유 스테이션 조식, 샐러드 조리
- **이상현상**: 종소리, 낙하 이상현상(부서진 물건·깨지는 거울·폐기)
- **연출·최적화**: 인트로 시네마틱, 렌더 스레드 라이팅 비용 절감
