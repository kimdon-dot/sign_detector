function export_cases()
% MIL 테스트 케이스를 pi_app 테스트(test_logic.cpp)가 읽는 CSV로 내보냄 → 생성 C++ 코드를 같은 기대값으로 확인
%   tests/unit_decide.xlsx, tests/unit_can_sender.xlsx   → cases/<모델>/<시트>.csv (시트 = MIL 케이스 하나)
%   unit_recognize의 Postprocess 블록 코드 + 무작위 입력 → cases/postprocess.csv (src/postprocess.cpp와 대조)
% 엑셀 케이스나 Postprocess 블록을 바꾸면 다시 실행 (gen_logic과 같이)
here = fileparts(mfilename('fullpath'));   % pi_app/tests
root = fileparts(fileparts(here));         % sign_detector
out = fullfile(here, 'cases');
if isfolder(out)
    rmdir(out, 's');
end
mkdir(out);
for m = ["unit_decide", "unit_can_sender"]
    export_xlsx(fullfile(root, 'tests', m + ".xlsx"), fullfile(out, m));
end
export_postprocess(root, fullfile(out, 'postprocess.csv'));
fprintf('export_cases: %s\n', out);
end

function export_xlsx(xlsx, dst)
mkdir(dst);
sheets = sheetnames(xlsx);
sheets = sheets(~startsWith(sheets, "_"));
for s = sheets'
    c = readcell(xlsx, 'Sheet', s);
    head = c(1, :);
    isTime = cellfun(@(v) (ischar(v) || isstring(v)) && strcmp(v, 'time'), head);
    t = find(isTime);
    assert(numel(t) == 2, 'export_cases: %s/%s: time 열이 2개가 아님', xlsx, s);
    cols = [2:t(2) - 1, t(2) + 1:size(c, 2)];   % 입력 열, 출력 열 (time 열 뺌)
    names = strings(1, numel(cols));
    port = "";
    for j = 1:numel(cols)
        v = head{cols(j)};
        bp = c(cellfun(@(x) (ischar(x) || isstring(x)) && startsWith(x, 'BlockPath:'), c(:, cols(j))), cols(j));
        if ~isempty(bp)   % 출력 열: 포트 이름은 BlockPath 끝 (unit_can_sender/send → send)
            port = string(regexprep(bp{1}, '^BlockPath:\s*.*/', ''));
        end
        isText = ischar(v) || isstring(v);
        el = {};
        if isText
            el = regexp(char(v), '^\((\d+),1\)$', 'tokens', 'once');
        end
        if ~isempty(el)   % 벡터 출력의 원소: data(1,1) → data[1]
            names(j) = port + "[" + el{1} + "]";
        elseif ~isempty(bp) || ~isText
            names(j) = port;
        else
            names(j) = v;
        end
    end
    isRow = cellfun(@(v) isnumeric(v) && ~isempty(v) && ~ismissing(v), c(:, 1));
    vals = nan(nnz(isRow), numel(cols));
    rows = find(isRow);
    for i = 1:numel(rows)
        for j = 1:numel(cols)
            v = c{rows(i), cols(j)};
            if isnumeric(v) && ~ismissing(v)
                vals(i, j) = v;
            end
        end
    end
    fid = fopen(fullfile(dst, s + ".csv"), 'w', 'n', 'UTF-8');
    fprintf(fid, '# inputs %d\n', t(2) - 2);
    fprintf(fid, '%s\n', strjoin(names, ','));
    fprintf(fid, char(strjoin(repmat("%.17g", 1, numel(cols)), ',') + "\n"), vals');
    fclose(fid);
end
end

function export_postprocess(root, file)
% 모델의 Postprocess 블록 코드를 그대로 임시 폴더에 꺼내 기대값을 만듦 (손으로 옮긴 C++와 대조)
addpath(fullfile(root, 'models'));
load_system('unit_recognize');
closer = onCleanup(@() close_system('unit_recognize', 0));
charts = sfroot().find('-isa', 'Stateflow.EMChart');
ch = charts(endsWith(string({charts.Path}), '/Postprocess'));
assert(isscalar(ch), 'export_cases: unit_recognize의 Postprocess 블록을 못 찾음');
tmp = tempname;
mkdir(tmp);
fid = fopen(fullfile(tmp, 'postprocess.m'), 'w', 'n', 'UTF-8');
fwrite(fid, ch.Script, 'char');
fclose(fid);
addpath(tmp);
cleanTmp = onCleanup(@() cellfun(@feval, {@() rmpath(tmp), @() rmdir(tmp, 's')}));

dd = Simulink.data.dictionary.open(fullfile(root, 'models', 'sign_detector.sldd'));
ddClose = onCleanup(@() close(dd));
sec = getSection(dd, 'Design Data');
conf = getValue(getEntry(sec, 'CONF_THRES'));
pad = getValue(getEntry(sec, 'EDGE_PAD'));
if isa(conf, 'Simulink.Parameter'), conf = conf.Value; end
if isa(pad, 'Simulink.Parameter'), pad = pad.Value; end

rng(26);
N = 40;        % 박스 수 (실제 6300개 대신 작게: 함수는 박스 수와 상관없음)
cases = 400;
fid = fopen(file, 'w', 'n', 'UTF-8');
fprintf(fid, '# conf %.17g pad %.17g anchors %d (각 줄: 기대 cls, 그다음 y(1..8, 1..N) 행 순서)\n', conf, pad, N);
for k = 1:cases
    y = make_case(k, N, conf, pad);
    cls = postprocess(reshape(y, 1, 8, N), conf, pad);
    fprintf(fid, '%d', cls);
    fprintf(fid, ',%.9g', y');   % 행 순서: y(1,1..N), y(2,1..N), ...
    fprintf(fid, '\n');
end
fclose(fid);
end

function y = make_case(k, N, conf, pad)
% 8 x N single. 경계값(신뢰도 = 기준, 박스가 여백에 딱 닿음), 동점, NaN을 섞음
y = zeros(8, N, 'single');
y(1, :) = 40 + 560 * rand(1, N);    % 중심 x
y(2, :) = 40 + 400 * rand(1, N);    % 중심 y
y(3, :) = 10 + 150 * rand(1, N);    % 너비
y(4, :) = 10 + 150 * rand(1, N);    % 높이
y(5:8, :) = rand(4, N) * (0.3 + 0.7 * rand);
i = randi(N);
switch mod(k, 8)
    case 0   % 신뢰도가 기준과 같음 → 0
        y(5:8, :) = min(y(5:8, :), single(conf) - 0.1);
        y(4 + randi(4), i) = single(conf);
    case 1   % 왼쪽 위가 여백에 딱 닿음 (x0 = pad → 0)
        y(5:8, i) = 0.99;
        y(3, i) = 40; y(1, i) = pad + 20;
    case 2   % 오른쪽 아래가 여백 바로 안 (통과)
        y(5:8, i) = [0.1; 0.2; 0.95; 0.3];
        y(3, i) = 40; y(1, i) = 640 - pad - 20.5;
        y(4, i) = 40; y(2, i) = 480 - pad - 20.5;
    case 3   % 동점: 같은 점수의 박스 두 개, 같은 박스 안 클래스 동점 → 앞의 것
        j = mod(i, N) + 1;
        y(5:8, :) = min(y(5:8, :), 0.4);
        y(5:8, i) = [0.3; 0.8; 0.8; 0.1];
        y(5:8, j) = [0.8; 0.3; 0.3; 0.1];
    case 4   % NaN 섞임
        y(4 + randi(4), randi(N)) = NaN;
        y(5:8, i) = [0.2; 0.1; 0.3; 0.9];
    otherwise   % 무작위 (박스가 화면 밖으로 나가는 경우 포함)
        y(1:2, :) = y(1:2, :) + 60 * randn(2, N);
end
end
