"""Calculator Pro untuk Gemind."""
import ast
import math
import re


UNITS = {
    "milimeter": ("panjang", 0.001), "millimeter": ("panjang", 0.001),
    "mm": ("panjang", 0.001),
    "sentimeter": ("panjang", 0.01), "centimeter": ("panjang", 0.01),
    "cm": ("panjang", 0.01),
    "meter": ("panjang", 1.0), "m": ("panjang", 1.0),
    "kilometer": ("panjang", 1000.0), "kilometre": ("panjang", 1000.0),
    "km": ("panjang", 1000.0),
    "miligram": ("massa", 0.001), "mg": ("massa", 0.001),
    "gram": ("massa", 1.0), "g": ("massa", 1.0),
    "kilogram": ("massa", 1000.0), "kg": ("massa", 1000.0),
    "ton": ("massa", 1000000.0),
    "mililiter": ("volume", 0.001), "milliliter": ("volume", 0.001),
    "ml": ("volume", 0.001),
    "liter": ("volume", 1.0), "litre": ("volume", 1.0), "l": ("volume", 1.0),
    "byte": ("data", 1.0), "bytes": ("data", 1.0),
    "kb": ("data", 1024.0), "kilobyte": ("data", 1024.0),
    "mb": ("data", 1024.0 ** 2), "megabyte": ("data", 1024.0 ** 2),
    "gb": ("data", 1024.0 ** 3), "gigabyte": ("data", 1024.0 ** 3),
    "tb": ("data", 1024.0 ** 4), "terabyte": ("data", 1024.0 ** 4),
}

UNIT_PATTERN = "|".join(
    sorted((re.escape(x) for x in UNITS), key=len, reverse=True)
)

CONVERSION = re.compile(
    rf"(-?\d+(?:\.\d+)?)\s*({UNIT_PATTERN})"
    rf"\s+(?:ke|menjadi|sama dengan)\s*({UNIT_PATTERN})\b",
    re.I
)

TEMPERATURE = re.compile(
    r"(-?\d+(?:\.\d+)?)\s*(?:derajat\s*)?"
    r"(celsius|celcius|fahrenheit|f)"
    r"\s+(?:ke|menjadi)\s*"
    r"(celsius|celcius|fahrenheit|f)\b",
    re.I
)

NUMBER = r"-?\d+(?:\.\d+)?"


def clean_number(value):
    value = float(value)
    if not math.isfinite(value):
        raise ValueError("Hasil tidak terdefinisi.")
    return f"{value:.10g}"


def convert_units(query):
    q = query.lower().replace(",", ".")

    temp = TEMPERATURE.search(q)
    if temp:
        value = float(temp.group(1))
        source = temp.group(2)
        target = temp.group(3)
        is_c = source in ("celsius", "celcius")
        target_c = target in ("celsius", "celcius")

        if is_c and not target_c:
            return f"{value:g} °C = {clean_number(value * 9 / 5 + 32)} °F"
        if not is_c and target_c:
            return f"{value:g} °F = {clean_number((value - 32) * 5 / 9)} °C"
        return f"{value:g} derajat {source} = {value:g} derajat {target}"

    match = CONVERSION.search(q)
    if not match:
        return None

    value = float(match.group(1))
    source = match.group(2).lower()
    target = match.group(3).lower()

    source_type, source_factor = UNITS[source]
    target_type, target_factor = UNITS[target]

    if source_type != target_type:
        return "Satuan tersebut berasal dari kategori yang berbeda."

    result = value * source_factor / target_factor
    return f"{value:g} {source} = {clean_number(result)} {target}"



def calculate_percentage(query):
    q = query.lower().replace(",", ".").strip()

    # Diskon dan potongan harga.
    match = re.search(
        rf"(?:diskon|potongan)\s+({NUMBER})\s*(?:persen|%)?"
        rf".*?(?:dari|untuk|harga)\s+({NUMBER})",
        q
    )
    if match:
        percent, price = map(float, match.groups())
        discount = price * percent / 100
        return (
            f"Harga awal: {clean_number(price)}\n"
            f"Diskon: {percent:g}% = {clean_number(discount)}\n"
            f"Harga setelah diskon: {clean_number(price - discount)}"
        )

    match = re.search(
        rf"({NUMBER})\s*(?:persen|%)\s+dari\s+({NUMBER})",
        q
    )
    if match:
        percent, value = map(float, match.groups())
        return (
            f"{percent:g}% dari {value:g} = "
            f"{clean_number(percent / 100 * value)}"
        )

    match = re.search(
        rf"({NUMBER})\s+(?:naik|bertambah)\s+"
        rf"({NUMBER})\s*(?:persen|%)",
        q
    )
    if match:
        value, percent = map(float, match.groups())
        return (
            f"{value:g} naik {percent:g}% = "
            f"{clean_number(value * (1 + percent / 100))}"
        )

    match = re.search(
        rf"({NUMBER})\s+(?:turun|berkurang)\s+"
        rf"({NUMBER})\s*(?:persen|%)",
        q
    )
    if match:
        value, percent = map(float, match.groups())
        return (
            f"{value:g} turun {percent:g}% = "
            f"{clean_number(value * (1 - percent / 100))}"
        )

    return None


def normalize_expression(expression):
    s = expression.lower().replace(",", ".").strip()
    s = s.replace("^", "**")
    s = re.sub(r"\bderajat\b", "", s)
    s = s.replace("akar kuadrat dari", "sqrt")
    s = s.replace("akar dari", "sqrt")
    s = re.sub(r"\bpangkat\b", "**", s)
    s = re.sub(r"\bfaktorial\s+(\d+)", r"factorial(\1)", s)

    s = re.sub(
        r"\b(sin|cos|tan|sqrt|log10|log|ln|abs|factorial)"
        r"\s+(-?\d+(?:\.\d+)?)",
        r"\1(\2)",
        s
    )
    s = re.sub(r"\bln\s*\(", "log(", s)

    # Perkalian implisit: 2x, 2(x), (2)(3), x(2).
    s = re.sub(r"(\d)\s*(x)\b", r"\1*x", s)
    s = re.sub(r"(\d)\s*\(", r"\1*(", s)
    s = re.sub(r"\)\s*(\d|x)", r")*\1", s)
    return s.strip()


FUNCTIONS = {
    "sqrt": math.sqrt,
    "sin": lambda x: math.sin(math.radians(x)),
    "cos": lambda x: math.cos(math.radians(x)),
    "tan": lambda x: math.tan(math.radians(x)),
    "log": math.log,
    "log10": math.log10,
    "abs": abs,
    "round": round,
    "floor": math.floor,
    "ceil": math.ceil,
    "factorial": math.factorial,
}

CONSTANTS = {
    "pi": math.pi,
    "e": math.e,
}


def safe_evaluate(expression):
    tree = ast.parse(expression, mode="eval")

    def visit(node):
        if isinstance(node, ast.Expression):
            return visit(node.body)

        if isinstance(node, ast.Constant):
            if type(node.value) in (int, float):
                return node.value

        if isinstance(node, ast.Name):
            if node.id in CONSTANTS:
                return CONSTANTS[node.id]

        if isinstance(node, ast.BinOp):
            left = visit(node.left)
            right = visit(node.right)

            if isinstance(node.op, ast.Add):
                return left + right
            if isinstance(node.op, ast.Sub):
                return left - right
            if isinstance(node.op, ast.Mult):
                return left * right
            if isinstance(node.op, ast.Div):
                return left / right
            if isinstance(node.op, ast.FloorDiv):
                return left // right
            if isinstance(node.op, ast.Mod):
                return left % right
            if isinstance(node.op, ast.Pow):
                if abs(right) > 1000 or abs(left) > 1e100:
                    raise ValueError("Pangkat terlalu besar.")
                return left ** right

        if isinstance(node, ast.UnaryOp):
            value = visit(node.operand)
            if isinstance(node.op, ast.USub):
                return -value
            if isinstance(node.op, ast.UAdd):
                return value

        if isinstance(node, ast.Call):
            if isinstance(node.func, ast.Name):
                name = node.func.id
                if name in FUNCTIONS and not node.keywords:
                    if len(node.args) not in (1, 2):
                        raise ValueError("Jumlah argumen fungsi tidak sesuai.")
                    return FUNCTIONS[name](*(visit(x) for x in node.args))

        raise ValueError("Ekspresi tidak didukung.")

    result = visit(tree)
    if isinstance(result, complex):
        raise ValueError("Hasil berupa bilangan kompleks.")
    return clean_number(result)



def polynomial(node):
    """Mengubah ekspresi menjadi koefisien a*x² + b*x + c."""
    if isinstance(node, ast.Expression):
        return polynomial(node.body)

    if isinstance(node, ast.Constant):
        if type(node.value) in (int, float):
            return [0.0, 0.0, float(node.value)]

    if isinstance(node, ast.Name) and node.id == "x":
        return [0.0, 1.0, 0.0]

    if isinstance(node, ast.UnaryOp):
        values = polynomial(node.operand)
        if isinstance(node.op, ast.USub):
            return [-v for v in values]
        if isinstance(node.op, ast.UAdd):
            return values

    if isinstance(node, ast.BinOp):
        left = polynomial(node.left)
        right = polynomial(node.right)

        if isinstance(node.op, (ast.Add, ast.Sub)):
            sign = 1 if isinstance(node.op, ast.Add) else -1
            return [left[i] + sign * right[i] for i in range(3)]

        if isinstance(node.op, ast.Mult):
            # Format koefisien: [a, b, c] untuk ax² + bx + c.
            a1, b1, c1 = left
            a2, b2, c2 = right

            # Perkalian hanya diterima jika hasilnya maksimal kuadrat.
            if (
                a1 * a2 != 0
                or a1 * b2 + b1 * a2 != 0
            ):
                raise ValueError(
                    "Persamaan hanya mendukung pangkat maksimal 2."
                )

            return [
                a1 * c2 + b1 * b2 + c1 * a2,
                b1 * c2 + c1 * b2,
                c1 * c2
            ]

        if isinstance(node.op, ast.Div):
            if right[0] != 0 or right[1] != 0 or right[2] == 0:
                raise ValueError("Pembagi harus berupa konstanta bukan nol.")
            return [v / right[2] for v in left]

        if isinstance(node.op, ast.Pow):
            if right[0] != 0 or right[1] != 0:
                raise ValueError("Pangkat harus berupa konstanta.")
            exponent = right[2]
            if exponent not in (0, 1, 2):
                raise ValueError("Persamaan hanya mendukung pangkat 0 sampai 2.")
            if exponent == 0:
                return [0.0, 0.0, 1.0]
            if exponent == 1:
                return left
            if left[0] != 0:
                raise ValueError("Pangkat persamaan terlalu tinggi.")
            return [
                left[1] ** 2,
                2 * left[1] * left[2],
                left[2] ** 2
            ]

    raise ValueError("Bentuk persamaan tidak didukung.")


def solve_equation(query):
    q = query.lower().replace(",", ".").strip()
    q = re.sub(
        r"^(selesaikan|hitung|cari nilai|tentukan)\s+",
        "",
        q
    )

    if "=" not in q or "x" not in q:
        return None

    left, right = q.split("=", 1)
    left = normalize_expression(left)
    right = normalize_expression(right)

    left_poly = polynomial(ast.parse(left, mode="eval"))
    right_poly = polynomial(ast.parse(right, mode="eval"))
    a, b, c = [left_poly[i] - right_poly[i] for i in range(3)]

    if abs(a) < 1e-12:
        if abs(b) < 1e-12:
            if abs(c) < 1e-12:
                return "Persamaan memiliki tak terhingga solusi."
            return "Persamaan tidak memiliki solusi."
        return f"Nilai x = {clean_number(-c / b)}"

    discriminant = b * b - 4 * a * c
    if discriminant < 0:
        return "Persamaan tidak memiliki solusi bilangan real."

    root = math.sqrt(discriminant)
    x1 = (-b + root) / (2 * a)
    x2 = (-b - root) / (2 * a)

    if abs(x1 - x2) < 1e-10:
        return f"Nilai x = {clean_number(x1)}"

    return (
        f"Nilai x₁ = {clean_number(x1)}\n"
        f"Nilai x₂ = {clean_number(x2)}"
    )


def calculator(query):
    q = str(query).strip()
    low = q.lower()

    result = convert_units(q)
    if result is not None:
        return result

    result = calculate_percentage(q)
    if result is not None:
        return result

    if "=" in q and "x" in low:
        try:
            return solve_equation(q)
        except (ValueError, TypeError, OverflowError, SyntaxError, ZeroDivisionError):
            return "Format persamaan belum didukung atau tidak valid."

    expression = re.sub(
        r"^(hitung|berapa hasil|hasil dari|kalkulasikan)\s+",
        "",
        q,
        flags=re.I
    )
    expression = expression.rstrip(" ?")
    expression = normalize_expression(expression)

    try:
        return safe_evaluate(expression)
    except ZeroDivisionError:
        return "Tidak bisa dibagi nol."
    except (ValueError, TypeError, OverflowError, SyntaxError):
        return "Ekspresi matematika tidak valid atau belum didukung."

def register(registry):
    def matcher(query):
        q = str(query).lower()

        if CONVERSION.search(q) or TEMPERATURE.search(q):
            return True

        if re.search(
            r"\b(diskon|potongan|naik|turun|bertambah|berkurang)\b.*(persen|%)",
            q
        ):
            return True

        if re.search(r"\b(sel esaikan|selesaikan|cari nilai)\b", q):
            return True

        if "=" in q and "x" in q:
            return True

        if re.search(
            r"\b(konversi suhu|derajat|faktorial|pangkat|"
            r"logaritma|akar kuadrat|akar dari)\b",
            q
        ):
            return True

        # Fungsi ilmiah dengan format derajat.
        if re.search(r"\b(sin|cos|tan)\b", q) and re.search(r"\d", q):
            return True

        # Ekspresi aritmetika langsung.
        expression = re.sub(
            r"^(hitung|berapa hasil|hasil dari|kalkulasikan)\s+",
            "",
            q
        ).strip().rstrip(" ?")

        if (
            re.fullmatch(r"[\d\s.+*/%()^-]+", expression)
            and re.search(r"\d", expression)
            and re.search(r"[+*/%^]", expression)
        ):
            return True

        return False

    registry.add(
        name="math_pro",
        description=(
            "Calculator Pro: persentase, diskon, pangkat, akar, "
            "trigonometri derajat, persamaan linear/kuadrat, "
            "konversi satuan dan suhu."
        ),
        handler=calculator,
        matcher=matcher,
        priority=10
    )
