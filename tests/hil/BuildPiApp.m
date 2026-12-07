classdef BuildPiApp < padv.Task
    % Process Advisor 태스크: pi_app을 Pi에 올려 빌드 (MATLAB 코드 생성 · 배포 없이)
    %   1. pi_app 소스를 묶어 Pi의 ~/sign_detector_app/에 올림 (build* 폴더는 빼고)
    %   2. Pi에서 bash build.sh: test_logic 빌드 · 실행 → 일반 · HIL 실행 파일 빌드
    % 결과: PA_Results/hil/build_log.txt. HIL은 ~/sign_detector_app/build-hil/sign_detector_app으로 (hil.sh 기본값)
    % PC에서 'ssh pi' · 'scp'가 비밀번호 없이 접속돼야 함

    properties (Constant)
        PiDir = "sign_detector_app"   % Pi 홈 아래 폴더
        Upload = ["src", "generated", "tests", "codegen", "systemd", "build.sh", "CMakeLists.txt", "README.md"]
    end

    methods
        function obj = BuildPiApp()
            obj@padv.Task("BuildPiApp", ...
                Title = "Build pi_app on Raspberry Pi", ...
                RequiredIterationArtifactType = "project", ...
                IterationQuery = "padv.builtin.query.FindProjectFile", ...
                DescriptionText = "pi_app 소스를 Raspberry Pi에 올려 g++로 빌드하고 로직 테스트(test_logic)를 실행합니다.");
            obj.OutputDirectory = fullfile('$DEFAULTOUTPUTDIR$', 'hil');

            % 입력 파일: Pi에서 빌드에 쓰는 파일 전부 (src, generated, tests, build.sh)
            % 프로세스 모델을 읽을 때 폴더를 훑어 목록을 만듦 (파일을 더하면 다음에 열 때 자동으로 들어감)
            obj.addInputQueries(padv.builtin.query.FindFileWithAddress(Path = buildInputs()));
        end

        function taskResult = run(obj, ~)
            outDir = char(obj.resolvePath(obj.OutputDirectory(1)));
            if ~isfolder(outDir), mkdir(outDir); end
            logFile = fullfile(outDir, 'build_log.txt');
            app = fullfile(fileparts(fileparts(fileparts(mfilename('fullpath')))), 'pi_app');

            % ── 1. 묶기 → 올리기 ──
            tgz = [tempname '.tgz'];
            cleanTgz = onCleanup(@() deleteIfExists(tgz));
            tar(tgz, cellstr(obj.Upload), app);
            [ok, log1] = piCommand("scp", """" + tgz + """ pi:/tmp/pi_app.tgz");

            % ── 2. Pi에서 풀고 빌드 (예전 소스 폴더는 지우고 풂: 없어진 생성 파일이 남지 않게) ──
            log2 = "";
            if ok
                d = "$HOME/" + obj.PiDir;
                remote = "set -e; mkdir -p " + d + "; cd " + d + "; rm -rf " + strjoin(obj.Upload, " ") + ...
                    "; tar xzf /tmp/pi_app.tgz; rm -f /tmp/pi_app.tgz; bash build.sh";
                [ok, log2] = piCommand("ssh", "pi """ + remote + """");
            end

            fid = fopen(logFile, 'w', 'n', 'UTF-8');
            fprintf(fid, '%s\n%s\n', log1, log2);
            fclose(fid);
            disp(log2);

            % ── 3. Process Advisor에 결과 알리기 ──
            taskResult = padv.TaskResult;
            taskResult.OutputPaths = string(logFile);
            if ok
                taskResult.Values.Pass = 1;
            else
                taskResult.Status = padv.TaskStatus.Fail;
                taskResult.Values.Fail = 1;
            end
        end
    end
end

function [ok, out] = piCommand(tool, args)
    % ssh / scp 실행. 접속 실패(255)면 3번까지 다시 시도
    cmd = tool + " -o BatchMode=yes -o ConnectTimeout=5 " + args;
    for attempt = 1:3
        [status, out] = system(cmd);
        if status ~= 255, break; end
        pause(1);
    end
    ok = status == 0;
    out = string(cmd) + newline + string(out);
    if ~ok
        out = out + newline + "(종료 코드 " + status + ")";
    end
end

function files = buildInputs()
    % pi_app/src · generated · tests 아래 파일 + build.sh (프로젝트 루트 기준 상대 경로, 1×N cell)
    root = fileparts(fileparts(fileparts(mfilename('fullpath'))));
    files = {fullfile('pi_app', 'build.sh')};
    for sub = ["src", "generated", "tests"]
        d = dir(fullfile(root, 'pi_app', sub, '**', '*'));
        d = d(~[d.isdir]);
        rel = erase(string(fullfile({d.folder}, {d.name})), [root filesep]);
        files = [files, cellstr(rel)]; %#ok<AGROW>
    end
end

function deleteIfExists(f)
    if isfile(f), delete(f); end
end
