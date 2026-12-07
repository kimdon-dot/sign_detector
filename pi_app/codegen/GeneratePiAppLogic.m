classdef GeneratePiAppLogic < padv.Task
    % Process Advisor 태스크: pi_app용 로직 코드 생성 + 테스트 케이스 내보내기
    %   gen_logic    → pi_app/generated/      (unit_decide, unit_can_sender의 Embedded Coder C++)
    %   export_cases → pi_app/tests/cases/    (MIL 엑셀 케이스 · Postprocess 대조 케이스, test_logic이 읽음)
    % 결과: PA_Results/pi_app/gen_log.txt. 생성 파일은 Git에 넣어 둠 (Pi 빌드에 MATLAB 불필요)

    methods
        function obj = GeneratePiAppLogic()
            obj@padv.Task("GeneratePiAppLogic", ...
                Title = "Generate pi_app Logic", ...
                RequiredIterationArtifactType = "project", ...
                IterationQuery = "padv.builtin.query.FindProjectFile", ...
                DescriptionText = "unit_decide · unit_can_sender를 Pi 보드 설정 없이 C++로 생성하고 MIL 케이스를 CSV로 내보냅니다.");
            obj.OutputDirectory = fullfile('$DEFAULTOUTPUTDIR$', 'pi_app');

            % 입력 파일: 이 중 하나라도 바뀌면 다시 생성
            f = @fullfile;
            obj.addInputQueries([ ...
                padv.builtin.query.FindFileWithAddress(Type = "sl_model_file", Path = { ...
                    f('models', 'unit_decide.slx'), f('models', 'unit_can_sender.slx'), ...
                    f('models', 'unit_recognize.slx')}), ...   % unit_recognize: Postprocess 블록 (export_cases)
                padv.builtin.query.FindFileWithAddress(Type = "sl_data_dictionary_file", Path = { ...
                    f('models', 'sign_detector.sldd')}), ...
                padv.builtin.query.FindFileWithAddress(Path = { ...
                    f('tests', 'unit_decide.xlsx'), f('tests', 'unit_can_sender.xlsx')}), ...
                padv.builtin.query.FindFileWithAddress(Type = "m_file", Path = { ...
                    f('pi_app', 'codegen', 'gen_logic.m'), f('pi_app', 'tests', 'export_cases.m')})]);
        end

        function taskResult = run(obj, ~)
            outDir = char(obj.resolvePath(obj.OutputDirectory(1)));
            if ~isfolder(outDir), mkdir(outDir); end
            logFile = fullfile(outDir, 'gen_log.txt');
            app = fileparts(fileparts(mfilename('fullpath')));   % pi_app

            before = openModels();
            if isfile(logFile), delete(logFile); end
            diary(logFile);
            try
                gen_logic();
                export_cases();
                ok = true;
            catch err
                disp(err.getReport('extended', 'hyperlinks', 'off'));
                ok = false;
            end
            diary off
            % 새로 연 모델 닫기 (열어 두면 이어서 도는 태스크가 영향을 받음)
            for b = setdiff(openModels(), before)
                close_system(b, 0);   % 0: 저장 안 함
            end

            taskResult = padv.TaskResult;
            taskResult.OutputPaths = [string(logFile); ...
                listFiles(fullfile(app, 'generated')); listFiles(fullfile(app, 'tests', 'cases'))];
            if ok
                taskResult.Values.Pass = 1;
            else
                taskResult.Status = padv.TaskStatus.Fail;
                taskResult.Values.Fail = 1;
            end
        end
    end
end

function names = openModels()
    % 지금 열려 있는 모델 · 라이브러리 이름 (1×N string)
    names = reshape(string(get_param(Simulink.allBlockDiagrams(), 'Name')), 1, []);
end

function files = listFiles(folder)
    % folder 아래 모든 파일 (N×1 string)
    d = dir(fullfile(folder, '**', '*'));
    d = d(~[d.isdir]);
    files = string(fullfile({d.folder}, {d.name}))';
end
