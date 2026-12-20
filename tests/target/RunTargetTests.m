classdef RunTargetTests < padv.Task
    % Process Advisor 태스크: TargetTest 실행. 결과: PA_Results/target/target_results.xml (JUnit), target_log.txt

    methods
        function obj = RunTargetTests()
            obj@padv.Task("RunTargetTests", ...
                Title = "Run On-Target Tests", ...
                RequiredIterationArtifactType = "project", ...
                IterationQuery = "padv.builtin.query.FindProjectFile", ...
                InputQueries = padv.builtin.query.FindFileWithAddress( ...
                    Path = {fullfile('tests', 'target', 'TargetTest.m'), fullfile('tests', 'target', 'target_test.sh')}), ...
                DescriptionText = "Raspberry Pi에서 TargetTest를 실행합니다.");
            obj.OutputDirectory = fullfile('$DEFAULTOUTPUTDIR$', 'target');
        end

        function taskResult = run(obj, ~)
            outDir = char(obj.resolvePath(obj.OutputDirectory(1)));
            if ~isfolder(outDir), mkdir(outDir); end
            xmlFile = fullfile(outDir, 'target_results.xml');
            logFile = fullfile(outDir, 'target_log.txt');

            % ── 1. 테스트 실행 (JUnit XML도 같이 만듦) ──
            suite = matlab.unittest.TestSuite.fromClass(?TargetTest); %#ok<NASGU> evalc 안에서 씀
            runner = matlab.unittest.TestRunner.withTextOutput;
            runner.addPlugin(matlab.unittest.plugins.XMLPlugin.producingJUnitFormat(xmlFile));
            log = evalc('results = runner.run(suite);');

            % ── 2. 로그 저장 ──
            fid = fopen(logFile, 'w', 'n', 'UTF-8');
            fprintf(fid, '%s', log);
            fclose(fid);
            disp(table(results));

            % ── 3. Process Advisor에 결과 알리기 ──
            taskResult = padv.TaskResult;
            taskResult.OutputPaths = [string(xmlFile), string(logFile)];
            taskResult.Values.Pass = nnz([results.Passed]);
            taskResult.Values.Fail = nnz(~[results.Passed]);
            if any(~[results.Passed])
                taskResult.Status = padv.TaskStatus.Fail;
            end
        end
    end
end
