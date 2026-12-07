function processmodel(pm)
    % Process Advisor 파이프라인 (CI 전체 단계)

    arguments
        pm padv.ProcessModel
    end

    %% Include/Exclude Tasks in processmodel

    includeModelMaintainabilityMetricTask = true;
    includeModelTestingMetricTask = true;
    includeModelStandardsTask = true;
    includeDesignErrorDetectionTask = false;
    includeFindClones = true;
    includeModelComparisonTask = false;
    includeSDDTask = true;
    includeSimulinkWebViewTask = true;
    includeTestsPerTestCaseTask = true;
    includeMergeTestResultsTask = true && includeTestsPerTestCaseTask;   % 병합할 MIL 결과가 있어야 함
    includeGenerateCodeTask = true;
    includeAnalyzeModelCode = true && padv.internal.util.isPolyspaceSupported && exist('polyspaceroot','file');
    includeProveCodeQuality = true && padv.internal.util.isPolyspaceSupported && (~isempty(ver('pscodeprover')) || ~isempty(ver('pscodeproverserver')));
    includeCodeInspection = false;
    includeGenerateRequirementsReport = false;
    includeIndexModelsTask = false;
    % pi_app 로직 생성 (gen_logic + export_cases). MATLAB만 있으면 됨
    includePiAppLogicTask = true;
    % Pi 빌드 + HIL 테스트 (pi_app · tests/hil). Pi 전원 · can0↔can1 연결 필요, 약 8분
    includeHilTasks = true && includePiAppLogicTask;

    %% Define Shared Path Variables

    pm.DefaultOutputDirectory = fullfile('$PROJECTROOT$', 'PA_Results');
    defaultResultPath = fullfile( ...
        '$DEFAULTOUTPUTDIR$','$ITERATIONARTIFACT$');

    %% Define Shared Queries
    % 쿼리는 기본으로 프로젝트에 안 넣은 파일까지 찾음 → Claude Code worktree(.claude/worktrees)의
    % 모델 복사본도 잡혀서 같은 코드 생성 폴더에 두 번 쓰다 실패함. 그래서 .claude 아래는 뺌
    excludePath = ".claude";
    findModels = padv.builtin.query.FindModels(Name="ModelsQuery", ExcludePath=excludePath);
    findSlModels = padv.builtin.query.FindArtifacts(ArtifactType="sl_model_file", ExcludePath=excludePath);
    % 테스트 케이스는 모델 이름으로 이어져서, 부모를 걸러도 worktree의 테스트 파일이 같이 잡힘 → 여기도 뺌
    findModelsWithTests = padv.builtin.query.FindModelsWithTestCases(Parent=findModels, ExcludePath=excludePath);
    findTestsForModel = padv.builtin.query.FindTestCasesForModel(Parent=findModels, ExcludePath=excludePath);
    % Pi에 올라가는 생성 코드는 이 두 모델뿐 (pi_app/generated). 카메라 · 추론 · CAN 송신은 손으로 쓴 C++
    % → 코드 생성 · Polyspace는 이 둘만
    findLogicModels = padv.builtin.query.FindFileWithAddress(Name="LogicModelsQuery", Type="sl_model_file", ...
        Path={fullfile('models','unit_decide.slx'), fullfile('models','unit_can_sender.slx')});

    %% Register Tasks

    %% Collect Model Maintainability Metrics
    if includeModelMaintainabilityMetricTask
        mmMetricTask = pm.addTask(padv.builtin.task.CollectMetrics( ...
            IterationQuery=padv.builtin.query.FindDesignModels(ExcludePath=excludePath)));
    end

    %% Check modeling standards
    if includeModelStandardsTask
        maTask = pm.addTask(padv.builtin.task.RunModelStandards(IterationQuery=findModels));
        maTask.ReportPath = fullfile( ...
            defaultResultPath,'model_standards_results');
        % 검사 목록: checks/model_standards.json (기본 목록 - R2026b에 없는 hisl_0311)
        maTask.addInputQueries(padv.builtin.query.FindFileWithAddress( ...
            Type='ma_config_file', Path=fullfile('checks','model_standards.json')));
    end

    %% Detect design errors
    if includeDesignErrorDetectionTask
        dedTask = pm.addTask(padv.builtin.task.DetectDesignErrors(IterationQuery=findModels)); %#ok<*UNRCH>
        dedTask.ReportFilePath = fullfile( ...
            defaultResultPath, 'design_error_detections','$ITERATIONARTIFACT$_DED');
    end

    %% Generate clone detection reports
    if includeFindClones
        %Across Model Clones Instance
        acrossModelCloneDetectTask = pm.addTask(padv.builtin.task.FindClones(Name = "FindAcrossModelClones", ...
            IterationQuery=findSlModels,Title=message('padv_spkg:builtin_text:FindClonesAcrossModelTitle').getString()));
        acrossModelCloneDetectTask.ReportPath = fullfile(defaultResultPath,'findAcrossModelClones');
        acrossModelCloneDetectTask.AcrossModelReportName = "$ITERATIONARTIFACT$_AcrossModelClonesReport";
        acrossModelCloneDetectTask.DetectLibraryClones = false;
        %Library Clones Instance
        libCloneDetectTask = pm.addTask(padv.builtin.task.FindClones(Name = "FindLibraryClones", ...
            IterationQuery=findSlModels,Title=message('padv_spkg:builtin_text:FindLibraryClonesTitle').getString()));
        libCloneDetectTask.ReportPath = fullfile(defaultResultPath,'findLibraryClones');
        libCloneDetectTask.LibraryReportName = "$ITERATIONARTIFACT$_LibraryClonesReport";
        libCloneDetectTask.DetectClonesAcrossModel = false;
    end

    %% Generate Model Comparison
    if includeModelComparisonTask
        mdlCompTask = pm.addTask(padv.builtin.task.GenerateModelComparison(IterationQuery=findModels));
        mdlCompTask.ReportPath = fullfile( ...
            defaultResultPath,'model_comparison');
    end

    %% Generate SDD report (System Design Description)
    if includeSDDTask
        sddTask = pm.addTask(padv.builtin.task.GenerateSDDReport(IterationQuery=findModels));
        sddTask.ReportPath = fullfile( ...
            defaultResultPath,'system_design_description');
        sddTask.ReportName = '$ITERATIONARTIFACT$_SDD';
    end

    %% Generate Simulink web view
    if includeSimulinkWebViewTask
        slwebTask = pm.addTask(padv.builtin.task.GenerateSimulinkWebView(IterationQuery=findModels));
        slwebTask.ReportPath = fullfile(defaultResultPath,'webview');
        slwebTask.ReportName = '$ITERATIONARTIFACT$_webview';
    end

    %% Run tests per test case
    if includeTestsPerTestCaseTask
        milTask = pm.addTask(padv.builtin.task.RunTestsPerTestCase(IterationQuery=findTestsForModel));
        milTask.OutputDirectory = fullfile( ...
            '$PROJECTROOT$','PA_Results','test_results');
    end

    %% Merge test results
    if includeTestsPerTestCaseTask && includeMergeTestResultsTask
        mergeTestTask = pm.addTask(padv.builtin.task.MergeTestResults(IterationQuery=findModelsWithTests, PredecessorTask=milTask));
        mergeTestTask.ReportPath = fullfile( ...
            '$PROJECTROOT$','PA_Results','test_results');
    end

    %% Collect Model Testing Metrics
    if includeModelTestingMetricTask
        mtMetricTask = pm.addTask(padv.builtin.task.CollectMetrics(Name="ModelTestingMetrics", IterationQuery=padv.builtin.query.FindUnits(ExcludePath=excludePath)));
        mtMetricTask.Title = message('padv_spkg:builtin_text:ModelTestingMetricDemoTaskTitle').getString();
        mtMetricTask.Dashboard = "ModelUnitTesting";
        mtMetricTask.ReportName = "$ITERATIONARTIFACT$_ModelTesting";
    end

    %% Generate Code
    if includeGenerateCodeTask
        codegenTask = pm.addTask(padv.builtin.task.GenerateCode(IterationQuery=findLogicModels));
    end

    %% Check coding standards
    if includeGenerateCodeTask && includeAnalyzeModelCode
        psbfTask = pm.addTask(padv.builtin.task.AnalyzeModelCode(IterationQuery=findLogicModels, PredecessorTask=codegenTask));
        psbfTask.ResultDir = fullfile(defaultResultPath,'bug_finder');
        psbfTask.ReportPath = fullfile(defaultResultPath,'bug_finder');
    end

    %% Prove Code Quality
    if includeGenerateCodeTask && includeProveCodeQuality
        pscpTask = pm.addTask(padv.builtin.task.AnalyzeModelCode(Name="ProveCodeQuality", IterationQuery=findLogicModels, PredecessorTask=codegenTask));
        pscpTask.Title = message('padv_spkg:builtin_text:PSCPDemoTaskTitle').getString();
        pscpTask.VerificationMode = "CodeProver";
        pscpTask.ResultDir = string(fullfile(defaultResultPath,'code_prover'));
        pscpTask.Reports = ["Developer", "CallHierarchy", "VariableAccess"];
        pscpTask.ReportPath = string(fullfile(defaultResultPath,'code_prover'));
        pscpTask.ReportNames = [...
            "$ITERATIONARTIFACT$_Developer", ...
            "$ITERATIONARTIFACT$_CallHierarchy", ...
            "$ITERATIONARTIFACT$_VariableAccess"];
    end

    %% Inspect Code
    if includeGenerateCodeTask && includeCodeInspection
        slciTask = pm.addTask(padv.builtin.task.RunCodeInspection(IterationQuery=findLogicModels, PredecessorTask=codegenTask));
        slciTask.ReportFolder = fullfile(defaultResultPath,'code_inspection');
    end

    %% Generate pi_app logic → Build pi_app on Pi → Run HIL tests
    % 모델 · 데이터 사전 · 엑셀 케이스가 바뀌면 다시 생성, pi_app 소스가 바뀌면 다시 빌드,
    % 빌드나 HilTest.m · hil.sh가 바뀌면 HIL 다시 실행
    if includePiAppLogicTask
        piLogicTask = pm.addTask(GeneratePiAppLogic());
    end
    if includeHilTasks
        piBuildTask = pm.addTask(BuildPiApp());
        piBuildTask.addInputQueries(padv.builtin.query.GetOutputsOfDependentTask(Task=piLogicTask));
        hilTask = pm.addTask(RunHilTests());
        hilTask.addInputQueries(padv.builtin.query.GetOutputsOfDependentTask(Task=piBuildTask));
    end

    %% Index Models
    if includeIndexModelsTask
        imTask = pm.addTask(padv.builtin.task.IndexModels(IterationQuery=findModels));
    end

    %% Generate Requirements report
    if includeGenerateRequirementsReport
        rqmtTask = pm.addTask(padv.builtin.task.GenerateRequirementsReport());
    end

    %% Set Task relationships

    %% Set Task Dependencies
    if includeGenerateCodeTask && includeCodeInspection
        slciTask.dependsOn(codegenTask);
    end
    if includeGenerateCodeTask && includeAnalyzeModelCode
        psbfTask.dependsOn(codegenTask);
    end
    if includeGenerateCodeTask && includeProveCodeQuality
        pscpTask.dependsOn(codegenTask);
    end
    if includeTestsPerTestCaseTask && includeMergeTestResultsTask
        mergeTestTask.dependsOn(milTask, "WhenStatus",{'Pass','Fail'});
    end
    if includeHilTasks
        piBuildTask.dependsOn(piLogicTask);   % 생성이 성공해야 Pi 빌드
        hilTask.dependsOn(piBuildTask);       % 빌드(test_logic 포함)가 성공해야 HIL 테스트
    end

    %% Set Task Run-Order
    if includeMergeTestResultsTask && includeModelTestingMetricTask
        mtMetricTask.runsAfter(mergeTestTask);
    end
    if includeSimulinkWebViewTask && includeModelMaintainabilityMetricTask
        slwebTask.runsAfter(mmMetricTask);
    end
    if includeModelStandardsTask && includeModelMaintainabilityMetricTask
        maTask.runsAfter(mmMetricTask);
    end
    if includeModelStandardsTask && includeSimulinkWebViewTask
        maTask.runsAfter(slwebTask);
    end
    if includeModelStandardsTask && includeFindClones
        acrossModelCloneDetectTask.runsAfter(maTask);
        libCloneDetectTask.runsAfter(maTask);
    end
    if includeDesignErrorDetectionTask && includeModelStandardsTask
        dedTask.runsAfter(maTask);
    end
    if includeModelComparisonTask && includeModelStandardsTask
        mdlCompTask.runsAfter(maTask);
    end
    if includeSDDTask && includeModelStandardsTask
        sddTask.runsAfter(maTask);
    end
    if includeTestsPerTestCaseTask && includeModelStandardsTask
        milTask.runsAfter(maTask);
    end
    if includeGenerateCodeTask && includeAnalyzeModelCode && includeProveCodeQuality
        pscpTask.runsAfter(psbfTask);
    end
    % 코드 생성은 정적 검사 · SDD · MIL 테스트 · 클론 탐지 · 메트릭 뒤에
    if includeGenerateCodeTask && includeModelStandardsTask
        codegenTask.runsAfter(maTask);
    end
    if includeGenerateCodeTask && includeSDDTask
        codegenTask.runsAfter(sddTask);
    end
    if includeGenerateCodeTask && includeMergeTestResultsTask
        codegenTask.runsAfter(mergeTestTask);
    end
    if includeGenerateCodeTask && includeFindClones
        codegenTask.runsAfter(acrossModelCloneDetectTask);
        codegenTask.runsAfter(libCloneDetectTask);
    end
    if includeGenerateCodeTask && includeModelTestingMetricTask
        codegenTask.runsAfter(mtMetricTask);
    end
    % Code Inspector는 Bug Finder 뒤에 (실행 의존성 없이 순서만)
    if includeGenerateCodeTask && includeAnalyzeModelCode ...
            && includeCodeInspection
        slciTask.runsAfter(psbfTask);
    end
    if includeGenerateRequirementsReport && includeMergeTestResultsTask
        rqmtTask.runsAfter(mergeTestTask);
    end
    % pi_app 로직 생성은 MIL 테스트 · 코드 생성 뒤에 (MIL로 확인한 모델에서 생성)
    if includePiAppLogicTask && includeMergeTestResultsTask
        piLogicTask.runsAfter(mergeTestTask);
    end
    if includePiAppLogicTask && includeGenerateCodeTask
        piLogicTask.runsAfter(codegenTask);
    end
    % HIL은 맨 마지막: 정적 검사 · 코드 검사 뒤에 Pi 빌드
    if includeHilTasks && includeGenerateCodeTask && includeAnalyzeModelCode
        piBuildTask.runsAfter(psbfTask);
    end
    if includeHilTasks && includeGenerateCodeTask && includeProveCodeQuality
        piBuildTask.runsAfter(pscpTask);
    end

    % Simulink Test 애드온이 있으면 모델 테스트 프로세스 추가
    if(~isempty(which('pasltest.addProcess')))
        pasltest.addProcess(pm);
    end

end
