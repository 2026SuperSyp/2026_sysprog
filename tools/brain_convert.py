"""배선 파일(parquet)을 C가 읽는 바이너리 brain.bin으로 바꾼다. 재현용 도구다.

    python3 tools/brain_convert.py <받은 파일 폴더> <결과 폴더> [--shuffle=씨앗]

게임은 이 도구를 쓰지 않는다. make brain-data는 이 도구로 미리 바꿔 둔 brain.bin을 저장소의 Release에서 받고
sha256을 맞춰 본다. 이 도구는 그 파일을 원본에서 다시 만들어 같은지 확인할 때 쓴다(make brain-data-raw).
numpy와 pyarrow가 필요하다(make brain-data-raw가 data/venv에 깐다).

받은 파일 폴더에 있어야 하는 것
    Connectivity_783.parquet   뉴런 사이의 연결 (FlyWire v783, Shiu 등 2024의 공개 자료)
    Completeness_783.csv       뉴런 목록. 줄 순서가 뉴런 번호다
    annotations.tsv            뉴런의 세포 유형 표 (flywire_annotations의 공개 자료)

만드는 것
    brain.bin          머리말 24바이트, 그 뒤로 줄 시작 위치(뉴런 수 + 1개, 4바이트씩),
                       받는 뉴런 번호(연결 수만큼, 4바이트씩), 세기(연결 수만큼, 2바이트씩)
    brain_groups.txt   게임이 쓰는 뉴런 집단. 이 도구가 아니라 C 도구 tools/brain_groups.c가 만든다
    brain_map.bin      뉴런의 위치. 이것도 tools/brain_groups.c가 만든다(집단 표와 위치 계산은 그쪽 하나에만 있다)
    shuffled/          --shuffle을 주면 배선을 섞은 대조용 뇌도 만든다(위 세 파일이 다 들어간다).
                       섞는 방법과 그대로 남는 통계는 tools/brain_shuffle.py에 있다
"""
import os
import struct
import subprocess
import sys


def make_groups(src, dst):
    """뉴런 집단 목록과 위치는 C 도구(tools/brain_groups.c)로 만든다. 저장소 맨 위 폴더에서 돌린다고 본다.
    빌드 폴더는 환경 변수 SSP_BUILD(기본 build/release)."""
    build = os.environ.get("SSP_BUILD", "build/release")
    tool = f"{build}/brain_groups"
    subprocess.run(["make", "-s", "--no-print-directory", f"MODE={os.path.basename(build)}", tool], check=True)
    subprocess.run([tool, src, dst], check=True)


def main(src, dst):
    import numpy as np
    import pyarrow.parquet as pq

    ids = [int(line.split(",")[0]) for line in open(f"{src}/Completeness_783.csv").read().split("\n")[1:] if line]
    index_of = {root: i for i, root in enumerate(ids)}
    n = len(ids)

    t = pq.read_table(f"{src}/Connectivity_783.parquet",
                      columns=["Presynaptic_ID", "Presynaptic_Index", "Postsynaptic_Index", "Excitatory x Connectivity"])
    pre_id = t["Presynaptic_ID"].to_numpy()
    pre = t["Presynaptic_Index"].to_numpy()
    post = t["Postsynaptic_Index"].to_numpy()
    w = t["Excitatory x Connectivity"].to_numpy()

    # 뉴런 번호가 목록의 줄 순서와 같은지, 보내는 뉴런 순서로 정렬돼 있는지, 세기가 2바이트에 들어가는지 확인한다.
    assert all(index_of[int(pre_id[k])] == int(pre[k]) for k in range(0, len(pre), 9973))
    assert (np.diff(pre) >= 0).all()
    assert pre.max() < n and post.max() < n
    assert -32768 <= w.min() and w.max() <= 32767

    row = np.zeros(n + 1, dtype=np.uint32)
    row[1:] = np.cumsum(np.bincount(pre, minlength=n))
    with open(f"{dst}/brain.bin", "wb") as f:
        f.write(struct.pack("<8sIIII", b"SSPBRAIN", 1, n, len(pre), 0))
        row.tofile(f)
        post.astype(np.uint32).tofile(f)
        w.astype(np.int16).tofile(f)
    print(f"뉴런 {n}개, 연결 {len(pre)}개")

    make_groups(src, dst)


if __name__ == "__main__":
    paths = [a for a in sys.argv[1:] if not a.startswith("--")]
    options = [a for a in sys.argv[1:] if a.startswith("--")]
    if len(paths) != 2 or any(not a.startswith("--shuffle") for a in options):
        sys.exit(__doc__)
    main(paths[0], paths[1])
    if options:
        sys.dont_write_bytecode = True
        import brain_shuffle
        seed = int(options[0].partition("=")[2] or 1)
        if not brain_shuffle.make(paths[1], f"{paths[1]}/shuffled", seed):
            sys.exit(1)
