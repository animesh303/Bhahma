# 06 AWS palette and omnibox: requirements

Prefix `PAL`. Milestone M3. Depends on: CONT-R1 (AWS mode), NAV-R5 (palette). Constraints: C6.

### PAL-R1 ARN parsing
The browser SHALL parse ARNs of the form `arn:<partition>:<service>:<region>:<account>:<resource>` into their parts, for the `aws`, `aws-us-gov` and `aws-cn` partitions.
- AC1: Unit tests cover resource forms `type/id`, `type:id`, a plain `id`, an empty region (IAM, S3), an empty account (S3) and paths with slashes (IAM paths, S3 keys).

### PAL-R2 ARN to console deep link
The browser SHALL map a parsed ARN to the AWS console URL of that resource, at minimum for these services:
- EC2 (instance, volume, security group, VPC, subnet)
- S3 (bucket, object)
- Lambda (function)
- IAM (role, user, policy)
- RDS (db, cluster)
- DynamoDB (table)
- CloudWatch Logs (log group)
- ECS (cluster, service, task)
- EKS (cluster)
- SQS (queue)
- SNS (topic)
- CloudFormation (stack)
- KMS (key)
- Secrets Manager (secret)
- Step Functions (state machine, execution)

- AC1: A table-driven unit test has one ARN → expected URL case for each mapping.
- AC2: An unmapped service falls back to the service's console home in that region.

### PAL-R3 Service catalog
The browser SHALL include an offline catalog of AWS console services: id, display name, aliases and a region-aware console path.
- AC1: It has at least 150 services. "ec2", "lambda", "cw", "logs", "ddb" and "sm" each resolve to the expected service.
- AC2: The catalog is data (a JSON resource), loaded lazily on first AWS query.

### PAL-R4 Omnibox ARN navigation
WHERE AWS mode is on, WHEN the user types or pastes a valid ARN into the omnibox THEN the default match SHALL be "Open in AWS console". It opens in the container whose account matches the ARN's account, if there is one.
- AC1: Pasting an ARN and pressing Enter lands on the resource URL (browser test).
- AC2: If no container matches the account, the omnibox offers a choice: the current tab, or a container picked from the profiles that have that account ID.

### PAL-R5 Omnibox keyword
WHERE AWS mode is on, typing `aws <query>` in the omnibox SHALL suggest catalog services, and recent console resources from history, for the active container's region.
- AC1: `aws lam` suggests Lambda. Enter opens the Lambda console in the current region.

### PAL-R6 Palette provider
WHERE AWS mode is on, the Ctrl+K palette SHALL include AWS results, all of which can be activated with Enter:
- services
- ARNs (when the query is an ARN)
- "Open console for profile X"
- "Switch region to R" (rewrites the current console URL)

- AC1: The `PaletteAws*` browser test covers each result type.

### PAL-R7 In-page ARN detection
WHERE AWS mode is on and "Linkify ARNs" is on (on by default within AWS mode), ARNs in page text SHALL be underlined. Hovering one shows the actions Open in console, Copy and Open in container.
- AC1: The script runs only on page text nodes, uses a `MutationObserver` with an idle-callback batch, and adds under 2 ms main-thread time per 1,000 text nodes (perf test on a fixture page).
- AC2: No linkification inside inputs, textareas or contenteditable.
- AC3: The script is not injected on pages where "Linkify ARNs" is disabled per site.
