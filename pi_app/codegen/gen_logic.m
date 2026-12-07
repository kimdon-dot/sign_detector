function gen_logic()
% unit_decide, unit_can_sender를 Pi 보드 설정 없이 순수 C++로 생성해 pi_app/generated/에 복사
%   gen_logic   % 프로젝트 루트 어디서든
% 모델 파일은 바꾸지 않음: 설정 복사본을 붙여 생성하고 저장하지 않고 닫음
% 생성 결과는 Git에 넣어 둠 → Pi에서 빌드할 때 MATLAB이 필요 없음
% 모델이나 데이터 사전(sign_detector.sldd)을 고치면 다시 실행
here = fileparts(mfilename('fullpath'));   % pi_app/codegen
app = fileparts(here);                     % pi_app
root = fileparts(app);                     % sign_detector
out = fullfile(app, 'generated');
work = fullfile(root, 'cache', 'pi_app_codegen');

% 단위 모델과 최상위 모델이 쓰는 주기: 데이터 사전 값 그대로
dd = Simulink.data.dictionary.open(fullfile(root, 'models', 'sign_detector.sldd'));
ddClose = onCleanup(@() close(dd));
p = read_params(dd);

% 이 함수 안에서만 생성 폴더를 바꿈 (Simulink 캐시와 섞이지 않게)
old = Simulink.fileGenControl('getConfig');
Simulink.fileGenControl('set', 'CacheFolder', work, 'CodeGenFolder', work, 'createDir', true);
restoreGen = onCleanup(@() Simulink.fileGenControl('setConfig', 'config', old));
addpath(fullfile(root, 'models'));

if isfolder(out)
    rmdir(out, 's');
end
mkdir(out);

% omit: 생성에서 뺄 블록. CAN Tx는 Pi CAN 블록(코드 생성 variant)이라 빼고, CAN 송신은 pi_app/src/can_tx.cpp가 맡음
models = struct('name', {'unit_decide', 'unit_can_sender'}, 'step', {p.INFER_PERIOD, p.CAN_PERIOD}, ...
    'omit', {{}, {'CAN Tx'}});
info = strings(0, 1);
for k = 1:numel(models)
    m = models(k).name;
    gen_one(m, models(k).step, models(k).omit);
    copy_sources(fullfile(work, [m '_ert_rtw']), fullfile(out, m));
    mi = Simulink.MDLInfo(fullfile(root, 'models', [m '.slx']));
    f = dir(fullfile(root, 'models', [m '.slx']));
    info(end + 1) = sprintf('%s  version %s  saved %s', m, mi.ModelVersion, f.date); %#ok<AGROW>
end
% 공유 유틸리티(rtwtypes.h 등): 두 모델이 같이 씀
copy_sources(fullfile(work, 'slprj', 'ert', '_sharedutils'), fullfile(out, 'shared'));

write_params_header(fullfile(out, 'sign_detector_params.h'), p);
write_info(fullfile(out, 'CODEGEN_INFO.txt'), info);
fprintf('gen_logic: %s\n', out);
end

function gen_one(m, step, omit)
load_system(m);
closer = onCleanup(@() close_system(m, 0));   % 설정 변경은 저장하지 않음
for i = 1:numel(omit)
    set_param([m '/' omit{i}], 'Commented', 'on');   % 저장하지 않으므로 모델 파일은 그대로
end
cs = copy(getActiveConfigSet(m));
cs.Name = 'PiAppCodegen';
set_param(cs, 'HardwareBoard', 'None');   % Pi 보드 훅(MW_target_hardware_resources 등) 없이
set_param(cs, 'ProdHWDeviceType', 'ARM Compatible->ARM Cortex-A (64-bit)');
set_param(cs, 'SystemTargetFile', 'ert.tlc');
set_param(cs, 'TargetLang', 'C++');
set_param(cs, 'CodeInterfacePackaging', 'Nonreusable function');   % 전역 함수 <m>_initialize/_step
set_param(cs, 'SolverType', 'Fixed-step');
set_param(cs, 'FixedStep', num2str(step));
set_param(cs, 'GenCodeOnly', 'on');
set_param(cs, 'GenerateSampleERTMain', 'off');
set_param(cs, 'GenerateReport', 'off');
set_param(cs, 'MatFileLogging', 'off');
set_param(cs, 'PostCodeGenCommand', '');
attachConfigSet(m, cs, true);
setActiveConfigSet(m, cs.Name);
slbuild(m);
end

function copy_sources(src, dst)
mkdir(dst);
files = [dir(fullfile(src, '*.cpp')); dir(fullfile(src, '*.h'))];
skip = {'ert_main.cpp', 'rtmodel.h'};   % main은 pi_app/src/main.cpp가 맡음
% 생성 코드는 Simulink 문자 인코딩(한국어 Windows: CP949) + CRLF → UTF-8 + LF로 저장 (Pi의 gcc · GitHub에서 한글 주석이 보이게)
enc = slCharacterEncoding();
for i = 1:numel(files)
    if ~ismember(files(i).name, skip)
        txt = fileread(fullfile(src, files(i).name), 'Encoding', enc);
        txt = strrep(txt, sprintf('\r\n'), newline);
        fid = fopen(fullfile(dst, files(i).name), 'w', 'n', 'UTF-8');
        fwrite(fid, txt, 'char');
        fclose(fid);
    end
end
end

function p = read_params(dd)
s = getSection(dd, 'Design Data');
names = {'INFER_PERIOD', 'CAN_PERIOD', 'CONF_THRES', 'EDGE_PAD', 'VOTE_N', 'VOTE_K', 'STALL_SEC', 'BOOT_SEC'};
for i = 1:numel(names)
    v = getValue(getEntry(s, names{i}));
    if isa(v, 'Simulink.Parameter')
        v = v.Value;
    end
    p.(names{i}) = double(v);
end
end

function write_params_header(file, p)
fid = fopen(file, 'w', 'n', 'UTF-8');
c = onCleanup(@() fclose(fid));
fprintf(fid, '/* gen_logic.m가 models/sign_detector.sldd에서 만든 파일. 직접 고치지 말 것 */\n');
fprintf(fid, '#ifndef SIGN_DETECTOR_PARAMS_H\n#define SIGN_DETECTOR_PARAMS_H\n\n');
desc = struct('INFER_PERIOD', '카메라 프레임 주기 [s]', 'CAN_PERIOD', 'CAN 송신 주기 [s] (SWR-04)', ...
    'CONF_THRES', '신뢰도 기준 (SWR-01)', 'EDGE_PAD', '화면 끝 여백 [px] (SWR-01)', ...
    'VOTE_N', '확정 창 프레임 수 (SWR-02, 생성 코드에 포함)', 'VOTE_K', '확정에 필요한 수 (SWR-02, 생성 코드에 포함)', ...
    'STALL_SEC', '인식 정지 판단 [s] (SWR-32, 생성 코드에 포함)', 'BOOT_SEC', '시작 대기 [s] (SWR-34, 생성 코드에 포함)');
f = fieldnames(p);
for i = 1:numel(f)
    fprintf(fid, 'static const double %-12s = %.17g; /* %s */\n', f{i}, p.(f{i}), desc.(f{i}));
end
fprintf(fid, '\n#endif\n');
end

function write_info(file, info)
fid = fopen(file, 'w', 'n', 'UTF-8');
c = onCleanup(@() fclose(fid));
fprintf(fid, 'pi_app/codegen/gen_logic.m로 생성. 직접 고치지 말 것\n');
% 생성 시각은 안 넣음: 모델이 같으면 결과 파일도 같게 (Git diff · Process Advisor가 바뀐 것으로 안 봄)
fprintf(fid, 'MATLAB %s\n', version);
fprintf(fid, '%s\n', info);
end
