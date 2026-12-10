# 06 AWS palette and omnibox: tasks

### PAL-T1 Write the ARN parser with unit tests
- Satisfies: PAL-R1
- Proof: `bhahma_unittests --gtest_filter=ArnParser*`.

### PAL-T2 Write the ARN → console URL table with unit tests
- Satisfies: PAL-R2
- Proof: `bhahma_unittests --gtest_filter=ArnConsoleUrl*`, with every required service covered.

### PAL-T3 Write services.json and the catalog loader with alias tests
- Satisfies: PAL-R3
- Proof: `bhahma_unittests --gtest_filter=ServiceCatalog*`, with a count of 150 or more.

### PAL-T4 Add the AwsProvider omnibox hook, ARN match and container routing
- Satisfies: PAL-R4
- Proof: The `OmniboxAwsArn*` browser test.

### PAL-T5 Add the `aws <query>` keyword suggestions
- Satisfies: PAL-R5
- Proof: The `OmniboxAwsKeyword*` browser test.

### PAL-T6 Add the AWS palette provider
- Satisfies: PAL-R6
- Proof: The `PaletteAws*` browser test.

### PAL-T7 Build the component extension, private API and component-loader hook
- Satisfies: PAL-R7
- Proof: The `AwsHelperExt*` browser test (loaded only in AWS mode).

### PAL-T8 Write the ARN linkify script, hover card and perf test
- Satisfies: PAL-R7
- Proof: The `ArnLinkify*` browser test with a fixture page, perf budget assertion and exclusions check.
