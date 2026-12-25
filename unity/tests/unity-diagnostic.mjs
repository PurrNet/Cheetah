// Unity emits native component errors without a severity prefix. The following trace can
// separate them from the exception raised when the script uses the missing component.
export function unityDiagnostic(line) {
    return /^(?:Assembly has duplicate references: |Can't add |Can't remove |Missing script |(?:[\w.]+.)?\w*Exception:)|error CS\d+|error PCS\d+|: error:|^purr: .*error|Scripts have compiler errors|BuildFailedException|^Purr: |^\s*= note:/.test(line);
}
