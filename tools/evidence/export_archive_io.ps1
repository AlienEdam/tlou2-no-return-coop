param(
    [Parameter(Mandatory)][string]$Trace,
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$OutputCsv,
    [string]$RecordedDevicePath
)
# Convert an existing Microsoft-Windows-Kernel-File ETL on the recorded machine or offline.
# For NT device paths, supply the exact recorded \Device\...\mods\modloader-merge.psarc.
# A saved Events XML export is also accepted. Reads only the supplied, completed trace.
$ErrorActionPreference='Stop'
if ([IO.Path]::GetFileName($Archive) -ine 'modloader-merge.psarc' -or ![IO.Path]::IsPathRooted($Archive)) {
    throw 'Use the full path to the merged archive from the recorded profile.'
}
if ([IO.File]::Exists($OutputCsv)) { throw 'Select a new output CSV path.' }
$paths = @($Archive.Replace('/','\'),('\??\'+$Archive.Replace('/','\')),('\\?\'+$Archive.Replace('/','\')))
if ($RecordedDevicePath) { $paths += $RecordedDevicePath.Replace('/','\') }
$pending=@{}; $opened=@{}; $processes=@{}
$rows=New-Object 'System.Collections.Generic.List[object]'
function Note($utc,$processId,$processName,$operation,$result,$detail,$fileObject) {
    $rows.Add([pscustomobject][ordered]@{Utc=$utc;PID=$processId;'Process Name'=$processName;Path=$Archive
        Operation=$operation;Result=$result;Detail=$detail;Handle=$fileObject})
}
function Number([string]$value) {
    if ($value -match '^0x') { return [Convert]::ToUInt64($value.Substring(2),16) }
    return [uint64]::Parse($value,[Globalization.CultureInfo]::InvariantCulture)
}
function Event($eventNode) {
    $system=$eventNode.System
    $provider=$system.Provider.Name
    if ($provider -notin 'Microsoft-Windows-Kernel-File','Microsoft-Windows-Kernel-Process') { return }
    $id=[int]$system.EventID
    $utc=[string]$system.TimeCreated.SystemTime
    $fields=@{}
    foreach ($v in $eventNode.EventData.Data) { $fields[$v.GetAttribute('Name')]=$v.InnerText }
    if ($provider -eq 'Microsoft-Windows-Kernel-Process') {
        if ($id -notin 1,2) { return }
        $processId=[string](Number $fields.ProcessID)
        $image=[IO.Path]::GetFileName([string]$fields.ImageName)
        if ($id -eq 1) { $processes[$processId]=$image }
        $op=if ($id -eq 1) {'Process Start'} else {'Process Exit'}
        Note $utc $processId $image $op '' '' ''
        if ($id -eq 2) { $processes.Remove($processId) }
        return
    }
    if ($id -in 12,30) {
        if ($fields.FileName -notin $paths) { return }
        $processId=[string](Number $system.Execution.ProcessID)
        $image=if ($processes[$processId]) {$processes[$processId]} else {''}
        $pending[$fields.Irp]=@{pid=$processId;name=$image;handle=$fields.FileObject;detail=("ShareAccess={0} CreateOptions={1}" -f $fields.ShareAccess,$fields.CreateOptions)}
    } elseif ($id -eq 24 -and $pending.ContainsKey($fields.Irp)) {
        $op=$pending[$fields.Irp];$pending.Remove($fields.Irp)
        $status=Number $fields.Status
        $result=switch ($status) {
            0 {'SUCCESS'} 3221225539 {'SHARING VIOLATION'} 3221225506 {'ACCESS DENIED'}
            default {'NTSTATUS 0x{0:X8}' -f $status}
        }
        Note $utc $op.pid $op.name 'CreateFile' $result $op.detail $op.handle
        if ($status -eq 0) { $opened[$op.handle]=$op }
    } elseif ($id -in 13,14 -and $opened.ContainsKey($fields.FileObject)) {
        # Cleanup releases share access. Close may run later in a system thread.
        $op=$opened[$fields.FileObject];$opened.Remove($fields.FileObject)
        Note $utc $op.pid $op.name 'CloseFile' 'SUCCESS' '' $op.handle
    }
}
$source=(Resolve-Path -LiteralPath $Trace).ProviderPath
if ([IO.Path]::GetExtension($source) -ieq '.etl') {
    Get-WinEvent -Path $source -Oldest | ForEach-Object { Event ([xml]$_.ToXml()).DocumentElement }
} else {
    $settings=New-Object Xml.XmlReaderSettings
    $settings.DtdProcessing=[Xml.DtdProcessing]::Prohibit
    $reader=[Xml.XmlReader]::Create($source,$settings)
    try {
        while (!$reader.EOF) {
            if ($reader.NodeType -eq [Xml.XmlNodeType]::Element -and $reader.LocalName -eq 'Event') {
                Event ([xml]$reader.ReadOuterXml()).DocumentElement
            } else { [void]$reader.Read() }
        }
    } finally { $reader.Dispose() }
}
$participants=@{}
foreach ($row in $rows) { if ($row.Operation -eq 'CreateFile') { $participants[$row.PID]=$true } }
if (!$participants.Count) { throw 'No completed open for the selected merged archive in the supplied trace.' }
$rows | Where-Object { $participants.ContainsKey($_.PID) } | Export-Csv -LiteralPath $OutputCsv -NoTypeInformation -Encoding UTF8 -NoClobber
